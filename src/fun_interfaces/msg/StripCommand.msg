# What the LED strip does until the next command. Off: MODE_SOLID with r g b = 0.

uint8 MODE_SOLID=0   # LEDs in [first, first+count) at the colour, the rest off
uint8 MODE_CHASE=1   # 8 LEDs on, 8 off, chasing along the strip

uint8 mode
uint8 r
uint8 g
uint8 b
uint16 first     # MODE_SOLID: first LED, 0-based
uint16 count     # MODE_SOLID: how many LEDs; 0 = the whole strip
uint16 step_ms   # MODE_CHASE: ms per step (10..10000); 0 = the Teensy's default
