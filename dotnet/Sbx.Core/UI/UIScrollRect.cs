using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.UI
{

  /// <summary>A scrollable area.</summary>
  public class UIScrollRect : Component
  {

    /// <summary>Scroll position, 0 to 1 per axis.</summary>
    public Vector2 NormalizedPosition
    {
      get { unsafe { Vector2 value; InternalCalls.UIScrollRect_GetNormalizedPosition(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIScrollRect_SetNormalizedPosition(UUID, &value); } }
    }

    /// <summary>Whether it scrolls sideways.</summary>
    public bool Horizontal
    {
      get { unsafe { return InternalCalls.UIScrollRect_GetHorizontal(UUID); } }
      set { unsafe { InternalCalls.UIScrollRect_SetHorizontal(UUID, value); } }
    }

    /// <summary>Whether it scrolls up and down.</summary>
    public bool Vertical
    {
      get { unsafe { return InternalCalls.UIScrollRect_GetVertical(UUID); } }
      set { unsafe { InternalCalls.UIScrollRect_SetVertical(UUID, value); } }
    }

    /// <summary>The child that scrolls: laid out at its natural size, moved by NormalizedPosition.</summary>
    /// <param name="content">The child node that scrolls.</param>
    public void SetContent(Node content)
    {
      unsafe { InternalCalls.UIScrollRect_SetContent(UUID, content.UUID); }
    }

  } // class UIScrollRect

} // namespace Sbx.Core.UI
