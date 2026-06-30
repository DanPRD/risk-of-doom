# Risk of DOOM
This is a fun project i decided to try, as i've always liked the visuals of old 2.5D games like doom and wolfenstein. It uses vector projection with an angle-based engine to show the world based on a 2D map. It also gave me an excuse to try and implement data structures like HashMaps in C!. Also included is a level editor that allows creating unique maps for the game. 

The name came from mixing Risk of Rain 2 and DOOM, although i havent really got round to implementation the 'game' side of things yet, and currently is more just a walking simulator...

There also may be signficiant bugs that are unknown to me, as i have not done proper testing as this is more of a hobby project, but i would be more than happy to fix anything anyone points out!.


## Building & Running

An [SDL3](https://wiki.libsdl.org/SDL3/FrontPage) installation is required to be discoverable on the PATH for compilation to succeed.

To use the textures for i have used but not included in the repo (as it would make the size massive), download them from the link in the resources section below, and unzip the file into the `resources` directory, and relaunch the editor, where then it should detect them.
### Editor
create a new build directory in the root of the folder, and type the following:
```
cmake ..
make run
```


### Renderer (Game)
Additional SDL3 libraries [SDL3_ttf](https://wiki.libsdl.org/SDL3_ttf/FrontPage) and [SDL3_image](https://wiki.libsdl.org/SDL3_image/FrontPage) are required to also be discoverable on the PATH.

In the root directory, run:
```
gcc renderer.c -o renderer -O3 -l SDL3 -l SDL3_image -l SDL3_ttf
```

## Resources Used
I have used a wide range of resources during my learning for this project, and have tried my best to maintain of them all:

- https://github.com/jdah/doomenstein-3d - from https://www.youtube.com/watch?v=fSjc8vLMg8c
- https://lodev.org/cgtutor/raycasting.html - raycasting tutorial
- https://fabiensanglard.net/gebbdoom/ - DOOM engine explanation
- https://bisqwit.iki.fi/jutut/kuvat/programming_examples/portalrendering.html - from https://www.youtube.com/watch?v=HQYsFshbkYw
- https://www.youtube.com/watch?v=huMO4VQEwPc - DOOM rendering example
- https://www.youtube.com/watch?v=ECqUrT7IdqQ&t=1466s - python raycasting example
- https://github.com/ocornut/imgui/wiki - used for learing how to program imgui
- https://mekworx.the-powerhouse.net/meks-box-o-skies/ - skybox textures
- https://screamingbrainstudios.itch.io/tiny-texture-pack - textures used for level geometry
- https://www.dafont.com/nokia-cellphone.font - font used for textbox rendering in game 
- https://benhoyt.com/writings/hash-table-in-c/ - used for some referencing in my own hashmap implementation


![renderer_image](examples/level1.png)

![editor_image](examples/editor.png)
