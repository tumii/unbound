# saveScreenshotTo does not document its success print

Area: app
Where: src/unbound/app/screenshot_writer.hpp saveScreenshotTo

`saveScreenshotTo` prints `[screenshot] <path>` on success, and `app_icon_preview` relies on that instead of printing the paths itself, but the Doxygen does not say so. Done when the Doxygen states the print.
