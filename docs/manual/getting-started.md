# Getting started

This page takes you from a source checkout to a cube you can move.

## Build the engine

The [README](https://github.com/KabelitzJ/sandbox#getting-started) lists the prerequisites.

```bash
git clone git@github.com:KabelitzJ/sandbox.git
cd sandbox
conan install . --build=missing -s build_type=Debug
cmake --preset x86_64-gcc-debug
cmake --build --preset x86_64-gcc-debug
```

The launcher and editor are in `build/x86_64/gcc/debug/bin/`.

## Create a project

1. Start `launcher`.
2. Click **New Project...** and choose the folder that should contain the project.
3. Enter a name and click **Create**. The editor opens.

Later, open the project again from the launcher's recent list or with **Open Project...**.

## Put something in the scene

In the Hierarchy, open the create menu and pick a cube from **3D Object**.
Make sure the scene's camera can see it, then save the scene with **Ctrl+S**.

## Write a script

1. In the Asset Browser, open the context menu and pick **C# Script**.
2. Name it `Mover`. The name you type becomes the class name.
3. Replace the file's content with this:

```csharp
using Sbx.Core;
using Sbx.Core.Components;
using Sbx.Core.Math;

public class Mover : Behavior
{
  public float Speed = 3.0f;

  public override void OnUpdate()
  {
    var transform = GetComponent<Transform>();

    if (transform == null)
    {
      return;
    }

    var direction = new Vector3(0.0f, 0.0f, 0.0f);

    if (Input.IsKeyDown(KeyCode.W)) { direction += Vector3.Forward; }
    if (Input.IsKeyDown(KeyCode.S)) { direction += Vector3.Back; }
    if (Input.IsKeyDown(KeyCode.A)) { direction += Vector3.Left; }
    if (Input.IsKeyDown(KeyCode.D)) { direction += Vector3.Right; }

    transform.Position += direction.Normalized() * (Speed * Time.DeltaTime);
  }
}
```

The editor recompiles scripts when their files change.
Compile errors show up in the Console.

## Attach it and play

1. Select the cube.
2. In the Inspector, click **Add Component** and pick `Mover` under **Script**.
3. Press **F5** to play, and move the cube with W, A, S and D. Click the Viewport first if nothing happens.
4. Press **F8** to stop. **F7** pauses.

`Speed` appears in the Inspector, see [Inspector fields](scripting/inspector-fields.md).

## Editing scripts in an IDE

The project's `assets` folder contains a generated C# project, so VS Code, Rider and Visual Studio offer completion and hover help for the engine API.

Scripts run optimized by default.
Set **Edit > Project Settings > General > Script Build Type** to **Debug** for line numbers in script errors and symbols for a debugger.
Built games always use Release.
