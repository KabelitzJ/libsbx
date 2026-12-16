using Sbx.Core;

namespace Sbx.Core.UI
{

  /// <summary>How a ContentSizeFitter sizes its rect along one axis.</summary>
  public enum ContentFitMode : uint
  {
    /// <summary>Leaves the rect's size alone.</summary>
    Unconstrained,
    /// <summary>Sizes the rect to its content's minimum size.</summary>
    MinSize,
    /// <summary>Sizes the rect to its content's preferred size (a layout group's children, a text).</summary>
    PreferredSize,
  }

  /// <summary>Resizes its own RectTransform to fit its content, e.g. a panel around a VerticalLayoutGroup.</summary>
  public class ContentSizeFitter : Component
  {

    /// <summary>How the width follows the content.</summary>
    public ContentFitMode HorizontalFit
    {
      get { unsafe { uint horizontal = 0, vertical = 0; InternalCalls.ContentSizeFitter_Get(UUID, &horizontal, &vertical); return (ContentFitMode)horizontal; } }
      set { unsafe { InternalCalls.ContentSizeFitter_Set(UUID, (uint)value, (uint)VerticalFit); } }
    }

    /// <summary>How the height follows the content.</summary>
    public ContentFitMode VerticalFit
    {
      get { unsafe { uint horizontal = 0, vertical = 0; InternalCalls.ContentSizeFitter_Get(UUID, &horizontal, &vertical); return (ContentFitMode)vertical; } }
      set { unsafe { InternalCalls.ContentSizeFitter_Set(UUID, (uint)HorizontalFit, (uint)value); } }
    }

  } // class ContentSizeFitter

} // namespace Sbx.Core.UI
