using System.Runtime.InteropServices;

namespace Sbx.Core.Math
{

  /// <summary>A half line.</summary>
  [StructLayout(LayoutKind.Sequential, Pack = 4)]
  public struct Ray
  {
    /// <summary>Start point.</summary>
    public Vector3 Origin;
    /// <summary>Direction.</summary>
    public Vector3 Direction ;

    /// <summary>Creates a ray.</summary>
    /// <param name="origin">Start of the ray.</param>
    /// <param name="direction">Direction of the ray.</param>
    public Ray(Vector3 origin, Vector3 direction)
    {
      Origin = origin;
      Direction = direction.Normalized();
    }

    /// <summary>The point at a distance along the ray.</summary>
    /// <param name="t">Multiple of Direction.</param>
    /// <returns>The point.</returns>
    public Vector3 GetPoint(float t)
    {
      return Origin + Direction * t;
    }

    /// <summary>The ray as text.</summary>
    /// <returns>The text.</returns>
    public override string ToString()
    {
      return $"Ray[Origin={Origin}, Direction={Direction}]";
    }

  } // struct Ray
}
