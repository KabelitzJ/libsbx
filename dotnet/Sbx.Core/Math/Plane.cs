using System.Runtime.InteropServices;
using Sbx.Core;

namespace Sbx.Core.Math
{

  /// <summary>A plane given by a unit normal and a distance term.</summary>
  [StructLayout(LayoutKind.Sequential, Pack = 4)]
  public struct Plane
  {

    /// <summary>Unit normal.</summary>
    public Vector3 Normal { get; set; }
    /// <summary>The d in dot(Normal, p) + d = 0.</summary>
    public float Distance { get; set; }

    /// <summary>Creates a plane.</summary>
    /// <param name="normal">Plane normal, normalized by the constructor.</param>
    /// <param name="point">A point on the plane.</param>
    public Plane(Vector3 normal, Vector3 point)
    {
      Normal = normal.Normalized();
      Distance = -Vector3.Dot(Normal, point);
    }

    /// <summary>Creates a plane.</summary>
    /// <param name="normal">Plane normal, normalized by the constructor.</param>
    /// <param name="distance">Signed distance term of the plane equation.</param>
    public Plane(Vector3 normal, float distance)
    {
      Normal = normal.Normalized();
      Distance = distance;
    }

    /// <summary>Signed distance, positive on the side the normal points to.</summary>
    /// <param name="point">The point.</param>
    /// <returns>The distance.</returns>
    public float GetDistanceToPoint(Vector3 point)
    {
      return Vector3.Dot(Normal, point) + Distance;
    }

    /// <summary>Whether a point is on the side the normal points to.</summary>
    /// <param name="point">The point.</param>
    /// <returns>True if so.</returns>
    public bool IsPointInFront(Vector3 point)
    {
      return GetDistanceToPoint(point) > 0f;
    }

    /// <summary>Intersects a ray with the plane.</summary>
    /// <param name="ray">The ray.</param>
    /// <param name="t">Distance along the ray to the hit, 0 if parallel.</param>
    /// <returns>True if the ray hits in front of its origin.</returns>
    public bool Raycast(Ray ray, out float t)
    {
      float denom = Vector3.Dot(Normal, ray.Direction);

      if (MathF.Abs(denom) > 1e-6f)
      {
        t = -(Vector3.Dot(Normal, ray.Origin) + Distance) / denom;

        return t >= 0.0f;
      }

      t = 0f;

      return false;
    }

    /// <summary>The plane as text.</summary>
    /// <returns>The text.</returns>
    public override string ToString()
    {
      return $"Plane[Normal={Normal}, Distance={Distance}]";
    }

  } // class Plane

} // namespace Sbx.Core.Math
