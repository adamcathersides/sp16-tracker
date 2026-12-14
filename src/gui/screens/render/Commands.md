# RENDER AUDIO: commands

No UiCommand ids. A render batch is started through the `RenderHost` interface (`RenderHost.h`) that the app hands
over in the `"render"` view (`RenderView::host`): `start(RenderRequest)` (MIX / tracks / SONG or PATTERN / repeats /
destination; the app adds TRACKER's pattern, the domain builds the jobs from it and the render.* preferences), `cancel()`,
`status()` read every frame. Without it RENDER shows a Toast "Rendering is not available".

The render.* preferences (`RenderColumns.h`) are plain ParamSource keys at scope 0 that the app's source must serve.
The same view carries what the song offers (`RenderView::tracks`: the tracks with notes, the stems that can be
rendered; `freeSlots`: the empty pool slots TO POOL can fill), refreshed by the app whenever it is read.
