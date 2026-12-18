# Set the volume of a looping sound. Several loops can play at once, on top of the PlayClip clip.
# volume > 0 starts the loop or changes its volume (no restart); volume 0 stops it.

string clip_id   # mapped to a file in clips.yaml, like PlayClip
float32 volume   # 0.0 .. 1.0
