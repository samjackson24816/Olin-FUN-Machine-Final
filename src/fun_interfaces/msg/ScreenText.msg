# Caption text on the HDMI screen (topic /screen/text): white with a dark outline, bottom centre,
# over whatever plays. It stays up until the next message. The topic is latched
# (reliable, transient local, depth 1), so subscribe with the same QoS.

string text   # "" = no text. A newline starts a new line.
