# How present a visitor is (topic /presence), from camera_node. Sent when the level changes;
# camera_node already filters it, so the brain can trust every change.

uint8 NOBODY=0       # nobody around
uint8 NEARBY=1       # someone in view, not at the machine yet
uint8 AT_MACHINE=2   # someone standing at the machine

builtin_interfaces/Time stamp
uint8 level
