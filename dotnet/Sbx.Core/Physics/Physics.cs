using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Physics
{

  /// <summary>
  /// Raycasts, shape casts and overlap tests against the active scene.
  /// Valid only while the game runs.
  /// </summary>
  public static class Physics
  {

    /// <summary>Casts a ray against colliders and terrain on every layer.</summary>
    /// <param name="ray">Origin and direction.</param>
    /// <param name="maxDistance">How far to look, in world units.</param>
    /// <param name="hit">The nearest hit, default when the method returns false.</param>
    /// <returns>True if something was hit within maxDistance.</returns>
    public static bool Raycast(Ray ray, float maxDistance, out RaycastHit hit)
    {
      return Raycast(ray, maxDistance, out hit, LayerMask.Everything);
    }

    /// <summary>Casts a ray against colliders and terrain on the given layers.</summary>
    /// <param name="ray">Origin and direction.</param>
    /// <param name="maxDistance">How far to look, in world units.</param>
    /// <param name="hit">The nearest hit, default when the method returns false.</param>
    /// <param name="layerMask">Only colliders on these layers count.</param>
    /// <returns>True if something was hit within maxDistance.</returns>
    public static bool Raycast(Ray ray, float maxDistance, out RaycastHit hit, LayerMask layerMask)
    {
      unsafe
      {
        ulong nodeUuid;
        Vector3 point;
        Vector3 normal;
        float distance;

        var didHit = InternalCalls.Physics_Raycast(&ray, maxDistance, layerMask.Value, &nodeUuid, &point, &normal, &distance);

        hit = didHit ? new RaycastHit(Node.Get(nodeUuid)!, point, normal, distance) : default;

        return didHit;
      }
    }

    /// <summary>
    /// Every node whose collider overlaps the sphere.
    /// Hits every layer, the overload with a layerMask filters.
    /// </summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="radius">Radius in world units.</param>
    /// <returns>The nodes.</returns>
    public static Node[] OverlapSphere(Vector3 center, float radius)
    {
      return OverlapSphere(center, radius, LayerMask.Everything);
    }

    /// <summary>
    /// Every node on a layer in layerMask whose collider overlaps the sphere.
    /// Allocates; prefer OverlapSphereNonAlloc for per-frame queries.
    /// </summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="radius">Radius in world units.</param>
    /// <param name="layerMask">Only colliders on these layers count.</param>
    /// <returns>The nodes.</returns>
    public static Node[] OverlapSphere(Vector3 center, float radius, LayerMask layerMask)
    {
      Span<ulong> uuids = stackalloc ulong[64];

      var total = QueryOverlapSphere(center, radius, layerMask, uuids);

      if (total > uuids.Length)
      {
        uuids = new ulong[total];
        total = System.Math.Min(QueryOverlapSphere(center, radius, layerMask, uuids), uuids.Length);
      }

      var results = new Node[total];

      for (var i = 0; i < total; ++i)
      {
        results[i] = Node.Get(uuids[i])!;
      }

      return results;
    }

    /// <summary>
    /// Fills results with up to results.Length overlapping nodes and returns how many were written.
    /// Allocates nothing for buffers up to 256.
    /// </summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="radius">Radius in world units.</param>
    /// <param name="results">Filled with up to results.Length nodes.</param>
    /// <param name="layerMask">Only colliders on these layers count.</param>
    /// <returns>How many were written.</returns>
    public static int OverlapSphereNonAlloc(Vector3 center, float radius, Node[] results, LayerMask layerMask)
    {
      Span<ulong> uuids = results.Length <= 256 ? stackalloc ulong[results.Length] : new ulong[results.Length];

      var written = System.Math.Min(QueryOverlapSphere(center, radius, layerMask, uuids), results.Length);

      for (var i = 0; i < written; ++i)
      {
        results[i] = Node.Get(uuids[i])!;
      }

      return written;
    }

    /// <summary>Sweeps a sphere against every layer. hit.Distance is how far it travels before touching.</summary>
    /// <param name="origin">Start center.</param>
    /// <param name="radius">Radius in world units.</param>
    /// <param name="direction">Direction to sweep along.</param>
    /// <param name="maxDistance">How far to look, in world units.</param>
    /// <param name="hit">The nearest hit, default when the method returns false.</param>
    /// <returns>True if something was hit.</returns>
    public static bool SphereCast(Vector3 origin, float radius, Vector3 direction, float maxDistance, out RaycastHit hit)
    {
      return ShapeCast(PhysicsShape.Sphere(origin, radius), direction, maxDistance, LayerMask.Everything, out hit);
    }

    /// <summary>Sweeps a sphere against the given layers.</summary>
    /// <param name="origin">Start center.</param>
    /// <param name="radius">Radius in world units.</param>
    /// <param name="direction">Direction to sweep along.</param>
    /// <param name="maxDistance">How far to look, in world units.</param>
    /// <param name="hit">The nearest hit, default when the method returns false.</param>
    /// <param name="layerMask">Only colliders on these layers count.</param>
    /// <returns>True if something was hit.</returns>
    public static bool SphereCast(Vector3 origin, float radius, Vector3 direction, float maxDistance, out RaycastHit hit, LayerMask layerMask)
    {
      return ShapeCast(PhysicsShape.Sphere(origin, radius), direction, maxDistance, layerMask, out hit);
    }

    /// <summary>Sweeps a box, its rotation held fixed.</summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="halfExtents">Half of the box size per axis.</param>
    /// <param name="orientation">Rotation of the shape.</param>
    /// <param name="direction">Direction to sweep along.</param>
    /// <param name="maxDistance">How far to look, in world units.</param>
    /// <param name="hit">The nearest hit, default when the method returns false.</param>
    /// <returns>True if something was hit.</returns>
    public static bool BoxCast(Vector3 center, Vector3 halfExtents, Quaternion orientation, Vector3 direction, float maxDistance, out RaycastHit hit)
    {
      return ShapeCast(PhysicsShape.Box(center, halfExtents, orientation), direction, maxDistance, LayerMask.Everything, out hit);
    }

    /// <summary>Sweeps a box, its rotation held fixed.</summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="halfExtents">Half of the box size per axis.</param>
    /// <param name="orientation">Rotation of the shape.</param>
    /// <param name="direction">Direction to sweep along.</param>
    /// <param name="maxDistance">How far to look, in world units.</param>
    /// <param name="hit">The nearest hit, default when the method returns false.</param>
    /// <param name="layerMask">Only colliders on these layers count.</param>
    /// <returns>True if something was hit.</returns>
    public static bool BoxCast(Vector3 center, Vector3 halfExtents, Quaternion orientation, Vector3 direction, float maxDistance, out RaycastHit hit, LayerMask layerMask)
    {
      return ShapeCast(PhysicsShape.Box(center, halfExtents, orientation), direction, maxDistance, layerMask, out hit);
    }

    /// <summary>Sweeps a capsule whose axis is its local Y.</summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="radius">Radius in world units.</param>
    /// <param name="height">Full height including both caps.</param>
    /// <param name="orientation">Rotation of the shape.</param>
    /// <param name="direction">Direction to sweep along.</param>
    /// <param name="maxDistance">How far to look, in world units.</param>
    /// <param name="hit">The nearest hit, default when the method returns false.</param>
    /// <returns>True if something was hit.</returns>
    public static bool CapsuleCast(Vector3 center, float radius, float height, Quaternion orientation, Vector3 direction, float maxDistance, out RaycastHit hit)
    {
      return ShapeCast(PhysicsShape.Capsule(center, radius, height, orientation), direction, maxDistance, LayerMask.Everything, out hit);
    }

    /// <summary>Sweeps a capsule whose axis is its local Y.</summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="radius">Radius in world units.</param>
    /// <param name="height">Full height including both caps.</param>
    /// <param name="orientation">Rotation of the shape.</param>
    /// <param name="direction">Direction to sweep along.</param>
    /// <param name="maxDistance">How far to look, in world units.</param>
    /// <param name="hit">The nearest hit, default when the method returns false.</param>
    /// <param name="layerMask">Only colliders on these layers count.</param>
    /// <returns>True if something was hit.</returns>
    public static bool CapsuleCast(Vector3 center, float radius, float height, Quaternion orientation, Vector3 direction, float maxDistance, out RaycastHit hit, LayerMask layerMask)
    {
      return ShapeCast(PhysicsShape.Capsule(center, radius, height, orientation), direction, maxDistance, layerMask, out hit);
    }

    /// <summary>
    /// Every node whose collider overlaps the box.
    /// Allocates.
    /// </summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="halfExtents">Half of the box size per axis.</param>
    /// <param name="orientation">Rotation of the shape.</param>
    /// <param name="layerMask">Only colliders on these layers count.</param>
    /// <returns>The nodes.</returns>
    public static Node[] OverlapBox(Vector3 center, Vector3 halfExtents, Quaternion orientation, LayerMask layerMask)
    {
      return OverlapShape(PhysicsShape.Box(center, halfExtents, orientation), layerMask);
    }

    /// <summary>
    /// Every node whose collider overlaps the box.
    /// Allocates.
    /// </summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="halfExtents">Half of the box size per axis.</param>
    /// <param name="orientation">Rotation of the shape.</param>
    /// <returns>The nodes.</returns>
    public static Node[] OverlapBox(Vector3 center, Vector3 halfExtents, Quaternion orientation)
    {
      return OverlapBox(center, halfExtents, orientation, LayerMask.Everything);
    }

    /// <summary>
    /// Every node whose collider overlaps the capsule.
    /// Allocates.
    /// </summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="radius">Radius in world units.</param>
    /// <param name="height">Full height including both caps.</param>
    /// <param name="orientation">Rotation of the shape.</param>
    /// <param name="layerMask">Only colliders on these layers count.</param>
    /// <returns>The nodes.</returns>
    public static Node[] OverlapCapsule(Vector3 center, float radius, float height, Quaternion orientation, LayerMask layerMask)
    {
      return OverlapShape(PhysicsShape.Capsule(center, radius, height, orientation), layerMask);
    }

    /// <summary>
    /// Every node whose collider overlaps the capsule.
    /// Allocates.
    /// </summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="radius">Radius in world units.</param>
    /// <param name="height">Full height including both caps.</param>
    /// <param name="orientation">Rotation of the shape.</param>
    /// <returns>The nodes.</returns>
    public static Node[] OverlapCapsule(Vector3 center, float radius, float height, Quaternion orientation)
    {
      return OverlapCapsule(center, radius, height, orientation, LayerMask.Everything);
    }

    private static bool ShapeCast(PhysicsShape shape, Vector3 direction, float maxDistance, LayerMask layerMask, out RaycastHit hit)
    {
      unsafe
      {
        ulong nodeUuid;
        Vector3 point;
        Vector3 normal;
        float distance;

        var didHit = InternalCalls.Physics_ShapeCast(&shape, &direction, maxDistance, layerMask.Value, &nodeUuid, &point, &normal, &distance);

        hit = didHit ? new RaycastHit(Node.Get(nodeUuid)!, point, normal, distance) : default;

        return didHit;
      }
    }

    private static Node[] OverlapShape(PhysicsShape shape, LayerMask layerMask)
    {
      Span<ulong> uuids = stackalloc ulong[64];

      var total = QueryOverlapShape(shape, layerMask, uuids);

      if (total > uuids.Length)
      {
        uuids = new ulong[total];
        total = System.Math.Min(QueryOverlapShape(shape, layerMask, uuids), uuids.Length);
      }

      var results = new Node[total];

      for (var i = 0; i < total; ++i)
      {
        results[i] = Node.Get(uuids[i])!;
      }

      return results;
    }

    private static int QueryOverlapShape(PhysicsShape shape, LayerMask layerMask, Span<ulong> uuids)
    {
      unsafe
      {
        fixed (ulong* uuidsPtr = uuids)
        {
          return (int)InternalCalls.Physics_OverlapShape(&shape, layerMask.Value, uuidsPtr, (uint)uuids.Length);
        }
      }
    }

    /** Writes up to uuids.Length hits and returns the total overlap count, which may be larger. */
    private static int QueryOverlapSphere(Vector3 center, float radius, LayerMask layerMask, Span<ulong> uuids)
    {
      unsafe
      {
        fixed (ulong* uuidsPtr = uuids)
        {
          return (int)InternalCalls.Physics_OverlapSphere(&center, radius, layerMask.Value, uuidsPtr, (uint)uuids.Length);
        }
      }
    }

  } // class Physics

} // namespace Sbx.Core.Physics
