# Map Viewer

A desktop map viewer for geodata, written in C++20 with **Vulkan 1.4**, Qt 6 and Slang
shaders. The whole earth is streamed as a Web Mercator tile pyramid: elevation,
satellite imagery and night lights are separate layers that can be stacked, blended and
shaded on the GPU.

This was a learning project to get familiar with modern Vulkan. That's why every Vulkan
object is created explicitly through a thin layer of my own RAII wrappers, without
vulkan-hpp, VMA or `QVulkanWindow`. Qt is only used for the window, input and the UI.

![Map Viewer with the layer panel, colored relief and hillshading](media/overview.jpg)

## Features

### Streamed tile pyramid

- **Whole earth, zoom 0 to 15.** The map is the XYZ tile pyramid in Web Mercator
  (EPSG:3857, 256 px tiles). Zooming in loads the visible tiles of the matching level,
  center first, straight from the tile servers.
- **Relative-to-center rendering.** World coordinates are doubles on the CPU; the GPU
  only gets camera-relative floats, so there is no jitter at street-level zoom.
- **Never an empty screen.** A tile that is still loading or uploading is drawn from the
  closest loaded ancestor (a sub-rectangle of its texture via UV offset/scale push
  constants).
- **Bounded caches.** GPU tiles are kept in an LRU with a fixed budget, and evicted
  textures go through deferred deletion until the frame that used them has finished.
  On disk, a tile cache (atomic writes, LRU by modification time) avoids repeated
  downloads.
- **Off the main thread.** Network requests are asynchronous, disk reads and PNG/JPEG
  decoding run on a thread pool, and tiles that scroll out of view are cancelled.

### Async uploads on the transfer queue

Tile textures are uploaded on the GPU's dedicated transfer queue, so loading never
stalls rendering (on the test GPU, a GTX 960, fps while loading went from 44 to 240):

- a 32 MiB staging ring buffer, one upload batch per frame;
- a **timeline semaphore** as upload counter, polled and never waited on by the CPU;
- explicit **queue family ownership transfer**: a release barrier on the transfer
  queue and the matching acquire on the graphics queue.

### Terrain shading

Elevation comes from AWS Terrain Tiles (terrarium PNG, decoded to R32F textures).
Hillshading is computed per fragment, with the ground size of a texel corrected for
Mercator's scale distortion (`1 / cosh(y / R)`), lit from the northwest as is common in
cartography, and with adjustable vertical exaggeration. Terrain can be drawn as colored
relief or as shading only, multiplied onto the imagery below.

| Sentinel-2 imagery | + hillshading from the elevation layer |
|---|---|
| ![Western Alps, satellite imagery only](media/alps_satellite.jpg) | ![The same view with hillshading multiplied on top](media/alps_satellite_hillshade.jpg) |

![Colored relief with hillshading in the Western Alps](media/alps_relief.jpg)

### Layers and blending

Layers are drawn bottom to top, each with visibility, opacity and a blend mode. Blend
modes are fixed-function blend state, so each mode is its own pipeline:
**normal** ("over"), **additive** (for night lights) and **multiply 2×** (for shading,
where 0.5 leaves the color unchanged). The swapchain is sRGB, so blending happens on
linear values.

| Sentinel-2 cloudless 2020 | NASA Blue Marble | NASA Black Marble night lights |
|---|---|---|
| ![World in Sentinel-2 imagery](media/world_satellite.jpg) | ![World in Blue Marble imagery](media/world_blue_marble.jpg) | ![World at night](media/world_night_lights.jpg) |
## Architecture

```
src/
  base/     logging, geometry, ring allocator            (no Qt)
  vk/       RAII Vulkan wrappers                         (no Qt)
  geo/      projections, tile pyramid                    (no Qt)
  data/     GDAL I/O, terrarium decoding, disk cache     (no Qt)
  render/   renderer, tile passes, camera, blend modes
  layers/   layer stack, tile sources, tile loading
  ui/       layer panel
  app/      main window, render window, tile manager glue
shaders/    Slang shaders; shaders/lib/ holds shared modules
```

- **Thin, explicit Vulkan layer** (`src/vk/`): move-only RAII wrappers for instance,
  device, swapchain, buffers, images, pipelines, descriptors and synchronization. They
  own lifetimes and remove boilerplate but don't hide what Vulkan does. Every `VkResult`
  is checked.
- **Reusable core.** `base`, `vk`, `geo` and `data` are separate CMake targets without a
  Qt dependency, enforced by the build. `render` does not include `data` headers;
  `app` converts between them.
- **Modern Vulkan 1.4:** dynamic rendering (no render pass objects),
  synchronization2 barriers, timeline semaphores, push descriptors for per-tile
  textures, manual memory allocation. Validation layers are always on in debug builds,
  and synchronization validation can be switched on with `--sync-validation`.
- **Shaders in Slang**, compiled to SPIR-V at build time, with shared modules for the
  camera, Mercator math, tile coordinates and colors.
## Building

Requirements: CMake ≥ 3.25, Ninja, a C++20 compiler, Qt 6 (Widgets, Gui, Network),
GDAL, and the [Vulkan SDK](https://vulkan.lunarg.com/) 1.4 (provides `slangc` and the
validation layers). Developed on Linux.

```sh
export VULKAN_SDK=/path/to/vulkan-sdk/x86_64
cmake --preset release        # or: debug (validation layers on)
cmake --build --preset release
./build/release/MapCreator
```

Options: `--sync-validation` (debug builds), `--quit-after <ms>`.
Downloaded tiles are cached in `~/.cache/MapCreator/tiles/`.

## Controls

| Input | Action |
|---|---|
| Left mouse drag | Pan |
| Mouse wheel | Zoom at the cursor |
| `H` | Toggle hillshading |
| `[` / `]` | Less / more vertical exaggeration |
| Layer panel | Visibility, opacity, blend mode, terrain style |

## Data credits

- Terrain: [AWS Terrain Tiles](https://registry.opendata.aws/terrain-tiles/) (Mapzen),
  built from SRTM, GMTED, ETOPO1 and other sources.
- Satellite imagery: [Sentinel-2 cloudless 2020](https://s2maps.eu) by EOX IT Services
  GmbH (contains modified Copernicus Sentinel data 2020), licensed
  [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/).
- Blue Marble and Black Marble night lights: NASA, via
  [GIBS](https://earthdata.nasa.gov/gibs).

The screenshots contain imagery from these sources under the same terms.
