using System;

namespace Sbx.Core.Attributes
{

  /// <summary>Shows a float or int field as a slider between Min and Max in the Inspector (unlike ClampValue, which keeps a drag box).</summary>
  [AttributeUsage(AttributeTargets.Field)]
  public class RangeAttribute : Attribute
  {
    /// <summary>Lower end of the slider.</summary>
    public double Min { get; set; }
    /// <summary>Upper end of the slider.</summary>
    public double Max { get; set; }

    /// <summary>Creates a slider range.</summary>
    /// <param name="min">Lower end.</param>
    /// <param name="max">Upper end.</param>
    public RangeAttribute(double min, double max)
    {
      Min = min;
      Max = max;
    }

  } // class RangeAttribute

} // namespace Sbx.Core.Attributes
