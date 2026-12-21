# Navigation

Navigation walks agents over a navmesh that is baked from the level's static colliders.
Bake it in the **Navigation** panel: the result is saved next to the scene as `<scene>.sbxnav` and loaded when the game starts.

## Profiles

A profile is one set of bake settings, and it gets its own navmesh.
Use one profile per agent size, for example people and vehicles.
Add them with **+** in the Navigation panel, or from a script:

```csharp
var people = NavProfile.Default;

var vehicles = NavProfile.Default;
vehicles.AgentRadius = 1.4f;
vehicles.CellSize = 0.4f;
vehicles.RuntimeObstacles = 1;

NavMesh.BakeProfiles(people, vehicles);
```

Set `NavAgent.Profile` to the index of the profile an agent uses.
An agent whose profile has no navmesh stays idle and logs a warning.

## Areas and costs

Add a **Nav Area** to a node to give the colliders on it and its children an area id from 0 to 63.
0 blocks every agent and 63 is what everything else gets.
The other ids mean what your game says: give each one a cost in a filter.

```csharp
const int Road = 1;
const int Mud = 2;

NavMesh.SetAreaCost(0, Road, 0.5f);
NavMesh.SetAreaCost(0, Mud, 4.0f);
NavMesh.SetAreaCost(1, Mud, NavMesh.Forbidden);
```

There are 8 filter slots and an agent picks one with `NavAgent.FilterIndex`.
Costs apply at the next path search.

### Area volumes

A **Nav Area Volume** sets the area of the walkable surface inside a box or cylinder, whatever collider it is made of.
Use it for a patch of mud or a no-go zone that has no collider of its own.
The node's position, yaw and scale place the volume, and a bigger priority wins where volumes overlap.
A volume never makes an unwalkable place walkable, so area 0 cuts a hole and every other id repaints the ground.
Volumes take effect at the next bake.

`NavMesh.GetAreaAt(point, profile)` tells which area is under a point, or -1 if there is no navmesh there.

## Queries

`FindPath` writes the corners into an array you keep, so it allocates nothing.

```csharp
private readonly Vector3[] _corners = new Vector3[32];

var count = NavMesh.FindPath(start, end, _corners, profile: 0);

for (var i = 0; i < count; i++)
{
  DebugDraw.Line(_corners[i], _corners[i + 1 < count ? i + 1 : i], Color.White);
}
```

`Raycast`, `MoveAlongSurface` and `SamplePosition` work on the navmesh of one profile the same way.

## Obstacles at runtime

Obstacles block agents while the game runs, for example a wreck or a barricade.
They only affect profiles baked with `RuntimeObstacles` set, which keeps the level's walkable triangles in memory.

```csharp
var handle = NavMesh.AddCylinderObstacle(wreckPosition, radius: 2.0f, height: 2.0f);

// later
NavMesh.RemoveObstacle(handle);
```

The tiles under an obstacle rebuild in the background and `NavMesh.PendingTiles` drops to 0 when the change is in effect.
Agents whose path crosses a rebuilt tile plan again from where they stand.
A rebake or scene load removes every obstacle.

## Groups, priority and following

* `Group`: agents with the same nonzero group never push each other apart.
* `Cohesion` and `CohesionRadius`: a member that gets more than `CohesionRadius` ahead of the center of its moving group slows down, up to the `Cohesion` fraction of its speed, so the group does not stretch out. It needs a nonzero `Group`.
* `Priority`: an agent is only pushed aside by agents of equal or higher priority.
* `SpeedCap`: an upper bound on the speed that you can change every frame.
* `Following` with `SetFollowGoal`: set the goal every frame and the agent keeps walking to it without searching again while the goal can be reached by walking from the end of the current path.
* `MaxTurnRate` and `CornerSmoothing`: let a vehicle round corners instead of turning on the spot.

```csharp
public override void OnUpdate()
{
  _agent.Following = true;
  _agent.SetFollowGoal(_goalPosition);
}
```

Set `_goalPosition` to wherever the agent should be, for example the leader's position plus an offset.

## Moving a group

Sending each member with `SetDestination` makes every one of them search for its own path, and around an obstacle some of them pick the left side and some the right.
`NavAgent.MoveGroup` sends them along one route instead.
The member nearest to the center of the group searches a path, and the others merge into it at the point nearest to them and follow it to the end.
Give one target per member, for example the slots of a formation, or a single target for all of them.

```csharp
NavAgent.MoveGroup(_squad, _formationSlots);
```

Members with a different profile or cost filter form separate subgroups, each with its own route.
After the order every member keeps its own path, so a member that has to plan again later may choose another side.

Formations and squad rules are game code built on these.
