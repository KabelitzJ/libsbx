namespace Sbx.Core.Math
{

  /// <summary>
  /// Deterministic simplex noise.
  /// Use different z values as seeds for independent channels.
  /// </summary>
  public static class Noise
  {

    /// <summary>Single octave simplex noise, roughly -1 to 1.</summary>
    /// <param name="x">X component.</param>
    /// <param name="y">Y component.</param>
    /// <param name="z">Z component.</param>
    /// <returns>The noise value.</returns>
    public static float Simplex(float x, float y, float z)
    {
      unsafe { return InternalCalls.Math_NoiseSimplex(x, y, z); }
    }

    /// <summary>Fractal noise summed over octaves, smoother and larger scale than Simplex.</summary>
    /// <param name="x">X component.</param>
    /// <param name="y">Y component.</param>
    /// <param name="z">Z component.</param>
    /// <param name="octaves">Number of layers.</param>
    /// <param name="lacunarity">Frequency multiplier per octave.</param>
    /// <param name="gain">Amplitude multiplier per octave.</param>
    /// <returns>The noise value.</returns>
    public static float Fractal(float x, float y, float z, uint octaves, float lacunarity = 2.0f, float gain = 0.5f)
    {
      unsafe { return InternalCalls.Math_NoiseFractal(x, y, z, octaves, lacunarity, gain); }
    }

  } // class Noise

} // namespace Sbx.Core.Math
