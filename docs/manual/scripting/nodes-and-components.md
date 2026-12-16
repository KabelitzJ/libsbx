# Nodes and components

A scene is a tree of <xref:Sbx.Core.Node> objects.
A node has a name, a layer and components.
Engine components live in `Sbx.Core.Components`, `Sbx.Core.Physics` and `Sbx.Core.UI`.
Scripts are components too.

## Getting components

`GetComponent<T>()` returns null when the node has no such component.

```csharp
using Sbx.Core;
using Sbx.Core.Components;

public class Describe : Behavior
{
  public override void OnCreate()
  {
    var transform = GetComponent<Transform>();

    Logger.Info("{0} is at {1}", Node?.Name, transform?.Position);
  }
}
```

Scripts are found by their exact type, not by a base class.
`HasComponent` only knows engine components and returns false for scripts, so use `GetComponent` for those.
`RemoveComponent` only removes engine components.

## Creating and destroying

```csharp
using Sbx.Core;
using Sbx.Core.Components;
using Sbx.Core.Math;

public class Spawner : Behavior
{
  private Node? _marker;

  public override void OnCreate()
  {
    _marker = Node.Create("Marker");

    var transform = _marker?.GetComponent<Transform>();

    if (transform != null)
    {
      transform.Position = new Vector3(0.0f, 2.0f, 0.0f);
    }

    _marker?.SetParent(Node);
  }

  public override void OnUpdate()
  {
    if (_marker != null && Input.IsKeyPressed(KeyCode.X))
    {
      _marker.Destroy();
      _marker = null;
    }
  }
}
```

`Destroy` also destroys the children.
It takes effect after the running batch of callbacks, so the node is still there for the rest of the current callback.
Drop your references to a destroyed node.

## Finding and toggling

`Node.Find(name)` searches every loaded node, so call it once and keep the result.
Prefer a `Node` field set in the Inspector, see [Inspector fields](inspector-fields.md).

`SetActive(false)` stops the updates of that node's scripts.
It does not change its children.
