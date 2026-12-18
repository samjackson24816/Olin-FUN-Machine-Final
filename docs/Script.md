# Show Script

What the machine says and does, scene by scene.

## Reboot (landing pad)

Every time the machine starts (Pi boot, restart or crash), it waits here. Everything is quiet and dark except the spare button, which glows dim white. It can stay here as long as needed. Pressing and releasing the spare button starts the show at Intro.

At any point in the show, holding the spare button for 5 seconds flashes it red, shows "RESTART" on the matrix, pulls the latest code, rebuilds, and comes back here. While it pulls and rebuilds, the screen shows what it is doing (downloading, building, starting the show).

## Intro

The machine is idle and no one is nearby. All lights are off except the big red button, which is dimly lit. Occasionally play voice lines: "Hello?", "ta ta ta", "tsk hmm hm hmm", *whistle*

When the machine detects someone nearby, call out to them. Maybe faintly turn on some lights or brighten the red button. The red button pulses. Voice lines: "Hey you there!", "Person… thing… detected movement", "Help me"

When the person approaches, go to Press the Button.

If the big red button is pressed during Intro (even if the camera hasn't seen anyone), skip Press the Button and go straight to Startup Sequence.

## Press the Button

The machine still looks mostly off. The red button pulses at full brightness. The machine calls out:
"Hey can you help power me on?"
"Press the big red glowing button"
"It may say something like *do not press*… you can ignore that"

While the person hesitates, occasionally cycle through: "Just click it", "c'mon its right there", "clickity click click", "big red button… calling your name"

If the person walks away, play: "No wait don't back away"

When the person presses the button, go to Startup Sequence.

## Startup Sequence

As soon as the red button is pressed, turn off its LED. Play a loud alarm, flash all the lights in the machine, and release a few marbles onto the marble run (probably with a solenoid). Turn on the LED matrix and start a 10 minute countdown in bright red. If the countdown ever reaches 0, go to Fail.

After a few seconds, stop the alarm and flashing. Turn on the machine lights but not the button light. Turn on the screen and play one of these voice lines with its video: "Oh hooray! You actually did it?!!" or "Thank you so much!" or "You really– thanks a million!"

Then go to A Big Problem.

## A Big Problem

Play voice line and video: "Now I don't mean to alarm you but the button may have started a self destruct sequence"

Play voice line and video: "Uh let me try fixing it". Halve the timer, then go straight to the next line.

Play voice line and video: "AH! Uhh try pulling that small lever on the left!"

If the person hesitates, play idle lines: "lever! On your left!", "You ever use a Bop It?", "ahem! Timer, lever!"

When the person starts pulling the lever, wait 2.5 seconds, then release the electromagnet so the lever falls off. Go to AUGHHH.

## AUGHHH

Play voice line and video: "AUGHHH Put it back! Put it back! Put it back!"

Keep the electromagnet off. Turn it back on only when the hall sensor sees the lever back in place (the firmware then grabs and holds it).

If the person hesitates, cycle through: "Ah why'd you do that?!", "put it back on"

When the lever is back on, play "whew, thanks" and go to Dollar Eater.

If the lever isn't back after 30 or 40 seconds, play "Forget about the lever" and go to Dollar Eater.

## Dollar Eater

Play voice line and video: "Hey do you have a dollar?". Light up the *yes* and *no* buttons.

While waiting, play idle lines: "I mean you were the one who broke my lever", "i feel like yout a little obligated"

If yes or no is pressed during an idle line, interrupt it and continue.

If no: play "No? WEAK" and go to Armed Button.

If yes: play "Oh we're saved" or "Thank goodness". Then (no dollar eater light for now) play "ok can you put one crisp US dollar into the money slot". Show an idle animation of the character looking around and twiddling their thumbs. If the person hesitates, play "I also take fives… tens…hundreds", then go back to the idle animation.

When the bill starts going in (detected by a switch), run the dollar eater motor to pull it in. Play processing noises on the speakers and a loading animation on the LEDs inside the machine (not the matrix). After a few seconds, play a rejected noise, turn the machine lights red, and show REJECTED on the LED matrix. The bill stays inside; the motor doesn't give it back. Return the lights and timer to normal, play "huh shame", and go to Armed Button.

## Armed Button

Play voice line and video of the character flipping through a book: "hmmm 'To reset the something something green button inside the machine' ". Play an animation of the character looking around, then: "There! Oh ok I see what's going on here"

Light one of the front buttons blue and play: "The blue button you have should move the hand"

First press: play a button noise, turn off the blue LED, and start moving the linear actuator slowly. Play "ah here we go". After about 2 seconds, stop the actuator abruptly. Play "What happened? Did you do something? Try pressing the button again". Light the blue button again.

Second press: play the button noise, turn off the blue LED, and move the actuator again. Play "Back on track smooth– AGAIN?". After only about 1 second, stop it abruptly. Play "you know what to do". Light the blue button again.

Third press: play the button noise, turn off the blue LED, and start moving the actuator slowly. Stop it after half a second. Play "Ok it's definitely moving less now. I think you're going to have to mash that button". Light the blue button again.

Mashing: on each press, play the button noise and turn off the blue LED only while the button is held down. Move the actuator forward a small random amount per press. After about 4 seconds of mashing, randomize the direction so it moves forward and backward. After another couple of seconds, turn off the blue LED for good and drive the actuator forward until the green button reads pressed, then stop. Play a victory jingle when the green button is pressed and release 2 or 3 marbles with the solenoid.

Play voice line and video: *character picks up book again to read* "to reset the gyroscope, marble run, and cryocooler press the green button inside the machine… Reading comprehension tsk tsk". Go to The Punch.

## The Punch

Play voice line and video: "My gut is saying the big lever on the right is our ticket out of this mess". Release whatever is stopping the lever from being pulled and the punching arm from coming out. Play idle rambling: "I mean if I were trying to make an emergency shut off I'd probably make it a big lever. Why didn't we try that first? Right like one big ka-thunk and the timer stops. Poof just like that. No more countdown, flashing lights. One big pull of the lever". The person should pull the lever during the rambling.

When the lever is pulled, interrupt with: "HAH! Did it get you? Really?" Light the yes/no buttons for a second, then play "Actually doesn't really matter". Go to Sliders.

## Sliders

Play voice line and video: " You know you haven't really been all that helpful. I'm gonna go try and fix the problem on my own, how about in the meantime you just play around with those sliders" *Character walks off screen*

There are three linear sliders. Pick a target on each one that is fairly far from where it is now. As soon as a slider moves, fade in a droning "noooooo". As a slider gets closer to its target, crossfade the "noooo" into a droning "yeeessss". Both audio files loop cleanly.

5 seconds after the sliders come alive, show "Sliders" as screen text. It stays until all three sliders are on target.

When all three sliders are on target (within some margin), play a ding and the line "Self Destruct Sequence Cancelled". Stop the countdown. Show "STATUS GOOD" on the LED matrix in green.

Play voice line and video: *Character walks back on screen* "I think I figured out how to disab– oh… No it's fine, I get it. You don't need me. I had a whole plan of fun activities for us to do" *holds up open binder with fun planner* "and maybe I started the self-destruct sequence. But we were having a good time!" Play an idle sad animation. Change the LED matrix to "STATUS :(" in blue. Go to Reconciliation.

## Reconciliation

Light up the green start button.

When it is pressed, play a robotic "start" sound and turn off the button LED. Play voice line and video: "aw your right. Lets start over. What's your favorite number?"

Wait for a key on the keypad. After each key, give the person one second to type another; the wait restarts with each key. Up to 16 characters are allowed. The letter keys a-f count as part of the number, like digits. (For now the wait is about 3 seconds from the last key instead of the 1 and 2 second waits above; more detailed keypad logic comes later.)

After the wait, or after 16 characters, play "No way! My favorite number is also" *person's number*. To say the number, play clips one after another. It is meant to look and sound choppy. There are recordings of the numbers 1-20, 20, 30, 40, 50, 60, 70, 80, 90, hundred, thousand, million, billion, trillion, quadrillion. Example: for 158,204 the lines are "one", "hundred", "thousand", "two", "hundred", "four".

Go to Lil' Jokes.

## Lil' Jokes

Work in progress. A place for anything else we want to add.

## Fail

Only if the countdown reaches 0 before "Self Destruct Sequence Cancelled". Show "You failed" on the LED matrix in red and turn all the lights red. Then go to Reset.

## Reset

Between shows, and after Fail. Wait until Lever 2 (the one that falls off) is reattached. Retract both linear actuators (punch and hand) for 10 seconds; their soft stops make this safe. A person refills the marbles and removes the bills from the dollar eater. When someone holds the start button for 3 seconds, go back to Intro.

## Display notes

Text that doesn't fit on the LED matrix scrolls, about 5 seconds per full pass, unless the scene asks for it to be shown all at once (wrapped, in a smaller font) or, while typing, only its end.

Screen text is a short pointer for the visitor, shown on the HDMI screen like a caption (white letters with a dark outline, bottom centre) on top of whatever is playing. A scene decides when it appears and goes; it always goes when the scene ends.
