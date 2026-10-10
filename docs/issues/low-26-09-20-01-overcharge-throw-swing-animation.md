# Throw-swing animation plays while overcharge suppresses the throw

Area: render-3d
Where: render (reads the throw cooldown)

While overcharged, the throw-swing animation still plays although nothing leaves the hand, because render reads the cooldown. The animation should not play when the throw is suppressed.
