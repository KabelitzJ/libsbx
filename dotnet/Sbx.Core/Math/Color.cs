using System.Runtime.InteropServices;

namespace Sbx.Core.Math
{
  /// <summary>A linear RGBA color.</summary>
  [StructLayout(LayoutKind.Sequential, Pack = 4)]
  public struct Color
  {

    /// <summary>Opaque white.</summary>
    public static Color White = new Color(1, 1, 1, 1);
    /// <summary>Opaque black.</summary>
    public static Color Black = new Color(0, 0, 0, 1);

    /// <summary>Red.</summary>
    public float R;
    /// <summary>Green.</summary>
    public float G;
    /// <summary>Blue.</summary>
    public float B;
    /// <summary>Alpha.</summary>
    public float A;

    /// <summary>Creates a color.</summary>
    /// <param name="r">Red, 0 to 1.</param>
    /// <param name="g">Green, 0 to 1.</param>
    /// <param name="b">Blue, 0 to 1.</param>
    /// <param name="a">Alpha, 0 to 1.</param>
    public Color(float r, float g, float b, float a = 1)
    {
      R = r;
      G = g;
      B = b;
      A = a;
    }

    /// <summary>The components as text.</summary>
    /// <returns>The text.</returns>
    public override string ToString()
    {
      return $"Color[R={R}, G={G}, B={B}, A={A}]";
    }

    /// <summary>Blends two colors. t is clamped.</summary>
    /// <param name="a">First value.</param>
    /// <param name="b">Second value.</param>
    /// <param name="t">Blend factor, 0 to 1.</param>
    /// <returns>The blend.</returns>
    public static Color Lerp(Color a, Color b, float t)
    {
      t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);

      return new Color(a.R + (b.R - a.R) * t, a.G + (b.G - a.G) * t, a.B + (b.B - a.B) * t, a.A + (b.A - a.A) * t);
    }

  } // struct Color
}
