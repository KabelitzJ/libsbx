namespace Sbx.Core.Math
{
  /// <summary>Degree and radian conversion.</summary>
  public static class Angle
  {
    private const float Deg2Rad = MathF.PI / 180f;
    private const float Rad2Deg = 180f / MathF.PI;

    /// <summary>Converts degrees to radians.</summary>
    /// <param name="degrees">Angle in degrees.</param>
    /// <returns>Angle in radians.</returns>
    public static float ToRadians(float degrees)
    {
      return degrees * Deg2Rad;
    }

    /// <summary>Converts radians to degrees.</summary>
    /// <param name="radians">Angle in radians.</param>
    /// <returns>Angle in degrees.</returns>
    public static float ToDegrees(float radians)
    {
      return radians * Rad2Deg;
    }

  } // class Angle

} // namespace Sbx.Core.Math
