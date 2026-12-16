using System;

namespace Sbx.Core.Attributes
{

  /// <summary>Limits the drag box of a float or int field to a range in the Inspector.</summary>
	[AttributeUsage(AttributeTargets.Field)]
	public class ClampValueAttribute : Attribute
	{
    /// <summary>Lower limit.</summary>
		public double Min { get; set; }
    /// <summary>Upper limit.</summary>
    public double Max { get; set; }

    /// <summary>Creates the attribute, set Min and Max as named arguments.</summary>
    public ClampValueAttribute()
    {
      
    }

    /// <summary>Creates the attribute with a range.</summary>
    /// <param name="min">Lower limit.</param>
    /// <param name="max">Upper limit.</param>
    public ClampValueAttribute(double min, double max)
    {
      Min = min;
      Max = max;
    }

	} // public class ClampValueAttribute

} // namespace Sbx.Attributes
