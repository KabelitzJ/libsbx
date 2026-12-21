# Data files

Game data such as unit stats or a tech tree is best kept in plain files that you can edit without recompiling.
Put them in `assets/StreamingAssets/`.
The asset system ignores file types it does not know, such as `.json`, so the files stay exactly as you wrote them.

A build copies `StreamingAssets` next to the packed assets instead of packing it, so the files can be read with `System.IO` in the editor and in a packaged game.
`Project.AssetsDirectory` is the folder to read them from.

```csharp
var path = Path.Combine(Project.AssetsDirectory, "StreamingAssets", "units.json");
var units = JsonSerializer.Deserialize<UnitTable>(File.ReadAllText(path));
```

Read the file once in `OnCreate` and keep the result, rather than reading it every frame.
