# What the LED matrix shows until the next command (matrix_node).

uint8 MODE_OFF=0
uint8 MODE_COUNTDOWN=1   # count down to countdown_end
uint8 MODE_TEXT=2        # show `text`
uint8 MODE_BARS=3        # full-height bars at the left and/or right edge
uint8 MODE_PIXELS=4      # a picture or looping animation (see pixels below)

# MODE_TEXT: what to do with text wider than the panel.
uint8 LAYOUT_SCROLL=0    # scroll right to left, over and over (default)
uint8 LAYOUT_FIT=1       # the biggest font that shows it on one line without scrolling
uint8 LAYOUT_TAIL=2      # for typing: keep the end in view, older characters drop off the left

uint8 mode
uint8 layout                             # MODE_TEXT
string text                              # MODE_TEXT
builtin_interfaces/Time countdown_end    # MODE_COUNTDOWN
bool bar_left                            # MODE_BARS
bool bar_right                           # MODE_BARS

# MODE_PIXELS: r g b bytes per pixel, row by row from the top left, one frame after another.
# Each frame shows for frame_sec, then the animation loops. Centred on the panel.
uint16 pixels_width
uint16 pixels_height
uint8[] pixels
float32 frame_sec

# Colour of the text, countdown or bars. 0 0 0 = matrix_node's default colour.
uint8 r
uint8 g
uint8 b
