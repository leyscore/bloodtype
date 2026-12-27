# What the window of the disk image shows. Read by dmgbuild; see ../mac-dmg.sh. The red carries black and white names alike.
import os
here = defines["here"]
app = defines["app"]
format = "ULMO"
filesystem = "HFS+"
files = [app]
symlinks = {"Applications": "/Applications"}
icon = os.path.join(app, "Contents/Resources/bloodtype.icns")
background = os.path.join(here, "dmg/background.png")
window_rect = ((240, 180), (640, 400))
icon_locations = {"Bloodtype.app": (170, 200), "Applications": (470, 200)}
default_view = "icon-view"
icon_size = 112
text_size = 13
show_status_bar = show_tab_view = show_toolbar = show_pathbar = show_sidebar = False
