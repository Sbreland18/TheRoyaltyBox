// Default bindings.ini for this disc, from its manual (CLAUDE.md §0.4). Included by bindings.cpp.
R"BKBINDINGS(# Sneak King keyboard and mouse bindings (user 0). Edit and restart the game.
# Each line: Control = input[, input...]. Inputs are SDL key names (W, Space, Left Ctrl,
# Left Shift, Return, Escape, Up, ...) or Mouse Left / Mouse Right / Mouse Middle / Mouse X1 /
# Mouse X2. A control left empty is unbound. A gamepad works at the same time.

# Gamepad buttons, with what each does in Sneak King (the game's manual)
# A: surprise, flourish, accept. Y: hide / unhide, special action. RT: sneak (Free Play), run
# (Challenge Mode). L button: first-person view. R button: camera zoom level. Start: pause
# menu. The manual's L and R buttons are the stick clicks: in the game, clicking the left stick
# looks through the King's eyes (again: back) and clicking the right stick changes the zoom.
A = Space, Return, Mouse Left
Y = E, Mouse Right
RightTrigger = Left Shift
LeftStickClick = V
RightStickClick = Z, Mouse Middle
Start = Escape
# Not in the manual's list: bound so every button can be reached (B also goes back in menus).
B = Backspace
X = R
Back = Tab
LeftTrigger = C
LB = Q
RB = F
# The D-pad also moves the King, and moves through the menus.
DpadUp = Up
DpadDown = Down
DpadLeft = Left
DpadRight = Right

# Left stick: move the King (Walk halves the deflection)
MoveForward = W
MoveBack = S
MoveLeft = A
MoveRight = D
Walk = Left Ctrl

# Right stick: the camera (the mouse moves it too, see MouseAim)
LookUp = I
LookDown = K
LookLeft = J
LookRight = L

# Menus: these go back a screen (as B) while a menu is up, instead of what else they are bound
# to; in the game Escape stays Start, which opens the pause menu.
MenuBack = Escape

# Mouse camera. stick: the mouse drives the right stick by its speed, full deflection at
# 1500 / MouseSensitivity counts per second. direct (each count turns the camera by a fixed
# angle) needs this game's camera hook, which is not written yet; until then it acts as stick.
MouseAim = stick
MouseSensitivity = 1.0
InvertY = false

# Gamepads with a gyroscope (DualSense, DualShock 4, Switch Pro, Steam Deck): turning the
# controller moves the camera, GyroSensitivity degrees per degree. InvertY applies too.
GyroAim = on
GyroSensitivity = 1.0
# DualSense adaptive triggers: resistance on both triggers, and a vibrating trigger while the
# game rumbles the controller.
AdaptiveTriggers = on
# The mouse in the game's menus: the row under the cursor is selected, a left click picks it,
# right click goes back, the wheel moves up and down.
MenuMouse = on
# Button prompts in the menus and on screen: auto (the symbols of the gamepad last used:
# PlayStation for a DualShock 4 or DualSense, Xbox for others), xbox or playstation.
ButtonPrompts = auto
# RT (sneak in Free Play, run in Challenge): hold (the game's own: held while RT is held) or
# toggle (a press keeps it until RT or Start is pressed again).
SneakMode = hold
)BKBINDINGS"
