#include "fun_hardware/mpv_session.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>

namespace fun_hardware
{

// request_id of a time-remaining query: this + the token. Below it, a request_id is a token.
const long TIME_REMAINING_REQUEST = 1000000000;
// SOUND_PLAYED: a time-remaining up to this is believed (mpv and PipeWire buffer ~0.35 s).
// More means mpv said "end of file" too early (seen on the Pi): ask again every
// DRAIN_REQUERY_SEC, and give up waiting DRAIN_SLACK_SEC after the first answer.
const double DRAIN_TRUST_SEC = 0.6;
const double DRAIN_REQUERY_SEC = 0.1;
const double DRAIN_SLACK_SEC = 1.0;

static double steady_seconds()
{
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}




// The text value of "key" in an mpv JSON line, or "" if it isn't there.
static std::string find_text(const std::string & line, const std::string & key)
{
  const std::string needle = "\"" + key + "\":\"";
  const size_t at = line.find(needle);
  std::string out;
  if (at == std::string::npos) {
    return out;
  }
  for (size_t i = at + needle.size(); i < line.size() && line[i] != '"'; i++) {
    if (line[i] == '\\' && i + 1 < line.size()) {
      i++;
    }
    out += line[i];
  }
  return out;
}




// The number value of "key" in an mpv JSON line, or `missing` if it isn't there.
static double find_number(const std::string & line, const std::string & key, double missing)
{

  const std::string needle = "\"" + key + "\":";
  const size_t at = line.find(needle);
  if (at == std::string::npos) {
    return missing;
  }
  const char * start = line.c_str() + at + needle.size();
  char * end = nullptr;
  const double number = std::strtod(start, &end);
  return end != start ? number : missing;
}

// `text` as a JSON string, with its quotes.
static std::string json_quote(const std::string & text)
{
  std::string out = "\"";
  for (char c : text) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else if (static_cast<unsigned char>(c) < 0x20) {
      out += ' ';
    } else {
      out += c;
    }
  }
  return out + "\"";
}

MpvSession::MpvSession(
  const std::vector<std::string> & command, const std::string & socket, End end,
  double start_timeout_sec)
: process_(command, socket), end_(end), start_timeout_sec_(start_timeout_sec)
{
  // Tells us when a file reaches its end (with --keep-open, mpv then keeps it loaded).
  process_.send_line(R"({"command":["observe_property",3,"eof-reached"]})");
}

void MpvSession::send_load(int token, const std::string & path, bool loop)
{
  process_.send_line(std::string(R"({"command":["set_property","loop-file",)") +
    (loop ? "\"inf\"" : "\"no\"") + "]}");
  // request_id is the token: mpv's reply names the playlist entry it made for this load.
  process_.send_line(R"({"command":["loadfile",)" + json_quote(path) + R"(,"replace"],"request_id":)" +
    std::to_string(token) + "}");
}

int MpvSession::load(const std::string & path, bool loop)
{
  const int token = ++next_token_;
  priming_token_ = -1;
  draining_token_ = -1;
  process_.send_line(R"({"command":["set_property","pause",false]})");
  send_load(token, path, loop);

  watched_token_ = start_timeout_sec_ > 0 ? token : -1;
  watched_path_ = path;
  watched_loop_ = loop;
  watched_reloaded_ = false;
  watched_since_ = steady_seconds();
  return token;
}

void MpvSession::stop()
{
  if (!silence_.empty()) {
    load_silence();  // a stopped mpv goes idle and closes its audio output
    return;
  }
  priming_token_ = -1;
  draining_token_ = -1;
  watched_token_ = -1;
  process_.send_line(R"({"command":["stop"]})");
}

void MpvSession::prime(const std::string & path)
{
  priming_token_ = ++next_token_;
  draining_token_ = -1;
  watched_token_ = -1;
  process_.send_line(R"({"command":["set_property","pause",true]})");
  send_load(priming_token_, path, false);
}

void MpvSession::rest_on(const std::string & silence)
{
  silence_ = silence;
  load_silence();
}

void MpvSession::load_silence()
{
  silence_token_ = load(silence_, false);
  watched_token_ = -1;
}

// Drawn on a 720-high canvas whose width follows the window. Not a subtitle: it stays up through
// every load and stop.
void MpvSession::overlay(const std::string & ass)
{
  if (ass.empty()) {
    process_.send_line(R"({"command":{"name":"osd-overlay","id":1,"format":"none","data":""}})");
  } else {
    process_.send_line(R"({"command":{"name":"osd-overlay","id":1,"format":"ass-events","data":)" +
      json_quote(ass) + R"(,"res_x":0,"res_y":720}})");
  }
}

void MpvSession::ask_time_remaining()
{
  process_.send_line(R"({"command":["get_property","time-remaining"],"request_id":)" +
    std::to_string(TIME_REMAINING_REQUEST + draining_token_) + "}");
}

std::vector<MpvSession::Event> MpvSession::poll()
{
  std::vector<Event> events;
  process_.poll();
  for (const std::string & line : process_.take_lines()) {
    handle_line(line, events);
  }
  check_start(events);

  const double now = steady_seconds();
  if (draining_token_ >= 0 && requery_at_ >= 0 && now >= requery_at_) {
    requery_at_ = -1;
    ask_time_remaining();
  }
  if (draining_token_ >= 0 && heard_at_ >= 0 && now >= heard_at_) {
    const int heard = draining_token_;
    events.push_back({Event::ENDED, heard, "eof"});
    draining_token_ = -1;
    // Rest on the silence, unless something newer was loaded since.
    if (!silence_.empty() && heard == next_token_ && heard == current_token_) {
      load_silence();
    }
  }
  return events;
}

// A load failed: report it, unless it was the priming load or the silence.
void MpvSession::failed(int token, std::vector<Event> & events)
{
  if (token == priming_token_) {
    priming_token_ = -1;
  } else if (token != silence_token_) {
    events.push_back({Event::ENDED, token, "error"});
    if (token == watched_token_) {
      watched_token_ = -1;
    }
  }
}

void MpvSession::handle_line(const std::string & line, std::vector<Event> & events)
{
  const std::string event = find_text(line, "event");
  const long entry = find_number(line, "playlist_entry_id", -1);
  const double request = find_number(line, "request_id", -1);

  // A reply to a command of ours.
  if (event.empty()) {
    const std::string error = find_text(line, "error");
    if (error.empty() || request < 0) {
      return;
    }
    if (request > TIME_REMAINING_REQUEST) {
      // How much of a sound that reached its end is still on the way to the speaker.
      if (request - TIME_REMAINING_REQUEST != draining_token_ || heard_at_ >= 0) {
        return;
      }
      const double now = steady_seconds();

      const double rest = error == "success" ? std::max(find_number(line, "data", 0), 0.0) : 0.0;

      if (deadline_ < 0) {
        deadline_ = now + rest + DRAIN_SLACK_SEC;
      }

      if (rest <= DRAIN_TRUST_SEC) {
        heard_at_ = now + rest;
      } else if (now >= deadline_) {
        heard_at_ = now;
      } else {
        requery_at_ = now + DRAIN_REQUERY_SEC;
      }

    } else if (error != "success") {
      failed(request, events);
    } else if (entry >= 0) {
      entry_token_[entry] = request;
      if (entry == unresolved_start_) {
        current_token_ = request;
        unresolved_start_ = -1;
      }
    }
    return;
  }

  if (event == "start-file") {

    if (entry_token_.count(entry)) {
      current_token_ = entry_token_[entry];

    } else {
      unresolved_start_ = entry;

    }
  } else if (event == "playback-restart") {
    if (current_token_ < 0 || playing_reported_ == current_token_) {
      return;
    }
    if (current_token_ == watched_token_) {
      watched_token_ = -1;  // it started
    }
    playing_reported_ = current_token_;
    if (current_token_ == priming_token_) {

      // Warmed up, drop the file and leave the player ready.
      priming_token_ = -1;
      process_.send_line(R"({"command":["stop"]})");
      process_.send_line(R"({"command":["set_property","pause",false]})");
      return;
    }

    if (end_ == LAST_FRAME) {

      // The screen's keep-open pause at the end of a file sometimes sticks to the next file.
      process_.send_line(R"({"command":["set_property","pause",false]})");
    }

    if (current_token_ != silence_token_) {
      events.push_back({Event::PLAYING, current_token_, ""});
    }
  } else if (event == "end-file") {

    // Only a failure is news, a replaced file ends with "stop", and a natural end is eof-reached.
    if (!entry_token_.count(entry)) {
      return;
    }

    const int token = entry_token_[entry];
    entry_token_.erase(entry);

    if (token == priming_token_ || find_text(line, "reason") == "error") {
      failed(token, events);
    }

  } else if (event == "property-change" && line.find("\"eof-reached\"") != std::string::npos &&
    line.find("\"data\":true") != std::string::npos)
  {
    if (current_token_ < 0 || current_token_ == silence_token_ || current_token_ == priming_token_) {
      return;
    }
    if (end_ == LAST_FRAME) {
      events.push_back({Event::ENDED, current_token_, "eof"});
    } else if (draining_token_ != current_token_) {
      draining_token_ = current_token_;
      heard_at_ = deadline_ = requery_at_ = -1;
      ask_time_remaining();
    }
  }
}

void MpvSession::check_start(std::vector<Event> & events)
{
  if (watched_token_ < 0 || steady_seconds() - watched_since_ < start_timeout_sec_) {
    return;
  }
  const int token = watched_token_;
  if (!watched_reloaded_) {
    // Load it again under the same token.
    draining_token_ = -1;
    if (end_ == LAST_FRAME) {
      process_.send_line(R"({"command":["set_property","pause",false]})");
    }
    send_load(token, watched_path_, watched_loop_);
    watched_reloaded_ = true;
    watched_since_ = steady_seconds();
    events.push_back({Event::RELOADED, token, ""});
    return;
  }
  stop();  // so it can't start late, after being given up
  watched_token_ = -1;
  events.push_back({Event::ENDED, token, "no-start"});
}

}  // namespace fun_hardware
