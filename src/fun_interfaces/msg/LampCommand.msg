# What one lamp should do until the next command. Which lamp comes from the topic name,
# e.g. /teensy/lamp_0. Off: value 0, period_ms 0.

uint8 value        # brightness 0..255
uint16 period_ms   # 0 = steady; 100..60000 = breathe from off to value and back, once per period
