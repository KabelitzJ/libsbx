# Physics

Add a **Shape Collider** to give a node a physical shape, and a **Rigidbody** to let physics move it.
Tick **Is Trigger** on a collider to detect overlaps without a physical response.

## Forces

Apply forces in `OnFixedUpdate`.
They are cleared after every step.

```csharp
using Sbx.Core;
using Sbx.Core.Math;
using Sbx.Core.Physics;

public class Thruster : Behavior
{
  public float Force = 20.0f;

  public override void OnFixedUpdate()
  {
    if (Input.IsKeyDown(KeyCode.Space))
    {
      GetComponent<Rigidbody>()?.AddForce(Vector3.Up * Force);
    }
  }
}
```

## Collisions and triggers

```csharp
using Sbx.Core;
using Sbx.Core.Physics;

public class ContactLogger : Behavior
{
  public override void OnCollisionEnter(Collision collision)
  {
    Logger.Info("hit {0}", collision.Other.Name);
  }

  public override void OnTriggerEnter(Collision collision)
  {
    Logger.Info("{0} entered", collision.Other.Name);
  }
}
```

## Queries

<xref:Sbx.Core.Physics.Physics> offers raycasts, shape casts and overlap tests.
A `LayerMask` limits them to some layers.

```csharp
using Sbx.Core;
using Sbx.Core.Components;
using Sbx.Core.Math;
using Sbx.Core.Physics;

public class GroundProbe : Behavior
{
  public float Reach = 5.0f;
  public LayerMask Mask = LayerMask.Everything;

  public override void OnFixedUpdate()
  {
    var transform = GetComponent<Transform>();

    if (transform == null)
    {
      return;
    }

    var ray = new Ray(transform.WorldPosition, Vector3.Down);

    if (Physics.Raycast(ray, Reach, out RaycastHit hit, Mask))
    {
      Logger.Info("{0} is {1} below", hit.Node.Name, hit.Distance);
    }
  }
}
```

A ray can hit the node's own collider, so put the caster on a layer the mask leaves out.

## Character controller

A **Character Controller** is an upright capsule that only moves when a script moves it.
It slides along walls and climbs steps and slopes.
`SimpleMove` takes a speed in meters per second and applies gravity.
`Move` takes a displacement and applies none.

```csharp
using Sbx.Core;
using Sbx.Core.Math;
using Sbx.Core.Physics;

public class Walker : Behavior
{
  public float Speed = 4.0f;

  public override void OnFixedUpdate()
  {
    var direction = new Vector3(0.0f, 0.0f, 0.0f);

    if (Input.IsKeyDown(KeyCode.W)) { direction += Vector3.Forward; }
    if (Input.IsKeyDown(KeyCode.S)) { direction += Vector3.Back; }

    GetComponent<CharacterController>()?.SimpleMove(direction * Speed);
  }
}
```
