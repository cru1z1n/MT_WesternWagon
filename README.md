# Western Freight Wagon

See the [mod guide](MT_WesternWagon/README.md) for gameplay and Workshop dependencies. The models, scripts, compiled rider clips, editable art, and local test tools are included here.

## Build locally

Install DayZ Tools and subscribe to Survivor Animations (Workshop item 2918418331). From the repository root run the generator and build script.

~~~powershell
python .\outputs\MT_WesternWagon\art-source\animation\build_wagon_graph.py --output .\MT_WesternWagon\anims\player_main
.\tools\western-wagon-test\Build-WesternWagon.ps1
~~~

Use the generator's optional --bank argument when Steam keeps Survivor Animations in a different library. Pass -DayZTools to the build script when DayZ Tools is installed elsewhere. The generated graph stays local, and the build reads or creates its signing key under your Windows local application data.

Some Blender authoring scripts use shared Shopping Trolley tooling in the full AMTMods workspace. Packaging uses the checked-in models, textures, and compiled clips.
