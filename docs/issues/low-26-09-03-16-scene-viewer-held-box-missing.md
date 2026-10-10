# scene_viewer heavy first-person switch shows no held box; mortar box colour

Area: tools
Where: tools/scene_viewer; heavy mortar box

`heavy --camera first --do switch:4@0` shows no held box in the lower right (`light --camera first` does show a light-grey box). `heavy --camera front --do switch:4@0,fire@200`: the boxes on the chest are light-grey / olive-brown / dark-blue, no dark-red mortar box; `250.bmp` is identical to `0.bmp` (no shell in front of the box); `600.bmp` has a green glow above the capsule; in first person `250.bmp` shows a green cone with a trail from bottom-centre. Whether green is the mortar shell's colour and where the red box went needs a developer decision; then fix or document.
