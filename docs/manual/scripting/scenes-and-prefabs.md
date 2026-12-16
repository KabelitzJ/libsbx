# Scenes and prefabs

## Loading scenes

<xref:Sbx.Core.SceneManager> loads scenes by name, by path or by their index in the scene list.
A built game can only load scenes listed in **Project Settings > Scenes**.
A load takes effect at the start of the next frame.

```csharp
using Sbx.Core;

public class LevelExit : Behavior
{
  public string NextScene = "levels/forest";

  public override void OnTriggerEnter(Sbx.Core.Physics.Collision collision)
  {
    SceneManager.LoadScene(NextScene);
  }
}
```

Loading a scene replaces the loaded ones.
Pass `LoadSceneMode.Additive` to load alongside them.
`Node.DontDestroyOnLoad(node)` keeps a node across a replacing load.

## Loading screens

`LoadSceneAsync` returns an operation you poll.
With `AllowSceneActivation` off, it waits at a progress of 0.9 until you turn it on.

```csharp
using Sbx.Core;

public class BackgroundLoad : Behavior
{
  public string SceneName = "levels/forest";

  private AsyncOperation? _operation;

  public override void OnUpdate()
  {
    if (_operation == null && Input.IsKeyPressed(KeyCode.Enter))
    {
      _operation = SceneManager.LoadSceneAsync(SceneName);
      _operation.AllowSceneActivation = false;
    }

    if (_operation != null && _operation.Progress >= 0.9f)
    {
      _operation.AllowSceneActivation = true;
    }
  }
}
```

## Prefabs

A prefab is a saved node with its children.
Create one from the Hierarchy with **Create Prefab...** in a node's context menu.
`Node.Instantiate` takes the prefab's path below `assets`.

```csharp
using Sbx.Core;
using Sbx.Core.Components;
using Sbx.Core.Math;

public class Dropper : Behavior
{
  public string Prefab = "prefabs/Crate.prefab";

  public override void OnUpdate()
  {
    if (!Input.IsKeyPressed(KeyCode.C))
    {
      return;
    }

    var crate = Node.Instantiate(Prefab);
    var transform = crate?.GetComponent<Transform>();

    if (transform != null)
    {
      transform.Position = new Vector3(0.0f, 5.0f, 0.0f);
    }
  }
}
```

The new node's scripts run `OnCreate` before `Instantiate` returns, so they do not yet see values you set afterwards.
