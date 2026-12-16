using Sbx.Core;

namespace Sbx.Core.UI
{

  /// <summary>A slider control.</summary>
  public class UISlider : Component
  {

    /// <summary>The current value.</summary>
    public float Value
    {
      get { unsafe { float value; InternalCalls.UISlider_GetValue(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UISlider_SetValue(UUID, value); } }
    }

    /// <summary>Value at the start.</summary>
    public float MinValue
    {
      get { unsafe { float value; InternalCalls.UISlider_GetMinValue(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UISlider_SetMinValue(UUID, value); } }
    }

    /// <summary>Value at the end.</summary>
    public float MaxValue
    {
      get { unsafe { float value; InternalCalls.UISlider_GetMaxValue(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UISlider_SetMaxValue(UUID, value); } }
    }

    /// <summary>Whether the value snaps to integers.</summary>
    public bool WholeNumbers
    {
      get { unsafe { return InternalCalls.UISlider_GetWholeNumbers(UUID); } }
      set { unsafe { InternalCalls.UISlider_SetWholeNumbers(UUID, value); } }
    }

    /// <summary>Whether the slider responds to input.</summary>
    public bool Interactable
    {
      get { unsafe { return InternalCalls.UISlider_GetInteractable(UUID); } }
      set { unsafe { InternalCalls.UISlider_SetInteractable(UUID, value); } }
    }

  } // class UISlider

} // namespace Sbx.Core.UI
