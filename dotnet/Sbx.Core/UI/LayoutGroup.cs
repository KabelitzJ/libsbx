using System.Runtime.InteropServices;

using Sbx.Core;

namespace Sbx.Core.UI
{

  /// <summary>Where a layout group puts its children when they don't fill it.</summary>
  public enum LayoutAlignment : uint
  {
    /// <summary>Top left.</summary>
    UpperLeft,
    /// <summary>Top center.</summary>
    UpperCenter,
    /// <summary>Top right.</summary>
    UpperRight,
    /// <summary>Middle left.</summary>
    MiddleLeft,
    /// <summary>Center.</summary>
    MiddleCenter,
    /// <summary>Middle right.</summary>
    MiddleRight,
    /// <summary>Bottom left.</summary>
    LowerLeft,
    /// <summary>Bottom center.</summary>
    LowerCenter,
    /// <summary>Bottom right.</summary>
    LowerRight,
  }

  // Mirrors the native interop's layout_group_data field for field (flags as 0/1).
  [StructLayout(LayoutKind.Sequential)]
  internal struct LayoutGroupData
  {
    /// <summary>Gap between children.</summary>
    public float Spacing;
    /// <summary>Padding on the left.</summary>
    public float PaddingLeft;
    /// <summary>Padding at the top.</summary>
    public float PaddingTop;
    /// <summary>Padding on the right.</summary>
    public float PaddingRight;
    /// <summary>Padding at the bottom.</summary>
    public float PaddingBottom;
    /// <summary>Where children go when they do not fill the group.</summary>
    public uint ChildAlignment;
    /// <summary>Whether the group sets the children's width.</summary>
    public uint ControlChildWidth;
    /// <summary>Whether the group sets the children's height.</summary>
    public uint ControlChildHeight;
    /// <summary>Whether children share leftover width.</summary>
    public uint ChildForceExpandWidth;
    /// <summary>Whether children share leftover height.</summary>
    public uint ChildForceExpandHeight;
  }

  /// <summary>Lays RectTransform children out in a row or column, in child order, sized from their LayoutElements.</summary>
  public abstract class LayoutGroup : Component
  {

    private protected abstract bool IsVertical { get; }

    /// <summary>Gap between children.</summary>
    public float Spacing
    {
      get => Get().Spacing;
      set => Edit((ref LayoutGroupData data) => data.Spacing = value);
    }

    /// <summary>Where children go when they do not fill the group.</summary>
    public LayoutAlignment ChildAlignment
    {
      get => (LayoutAlignment)Get().ChildAlignment;
      set => Edit((ref LayoutGroupData data) => data.ChildAlignment = (uint)value);
    }

    /// <summary>Whether the group sets the children's width.</summary>
    public bool ControlChildWidth
    {
      get => Get().ControlChildWidth != 0;
      set => Edit((ref LayoutGroupData data) => data.ControlChildWidth = value ? 1u : 0u);
    }

    /// <summary>Whether the group sets the children's height.</summary>
    public bool ControlChildHeight
    {
      get => Get().ControlChildHeight != 0;
      set => Edit((ref LayoutGroupData data) => data.ControlChildHeight = value ? 1u : 0u);
    }

    /// <summary>Whether children share leftover width.</summary>
    public bool ChildForceExpandWidth
    {
      get => Get().ChildForceExpandWidth != 0;
      set => Edit((ref LayoutGroupData data) => data.ChildForceExpandWidth = value ? 1u : 0u);
    }

    /// <summary>Whether children share leftover height.</summary>
    public bool ChildForceExpandHeight
    {
      get => Get().ChildForceExpandHeight != 0;
      set => Edit((ref LayoutGroupData data) => data.ChildForceExpandHeight = value ? 1u : 0u);
    }

    /// <summary>Sets the space kept inside the group's edges.</summary>
    /// <param name="left">Left padding.</param>
    /// <param name="top">Top padding.</param>
    /// <param name="right">Right padding.</param>
    /// <param name="bottom">Bottom padding.</param>
    public void SetPadding(float left, float top, float right, float bottom)
    {
      Edit((ref LayoutGroupData data) =>
      {
        data.PaddingLeft = left;
        data.PaddingTop = top;
        data.PaddingRight = right;
        data.PaddingBottom = bottom;
      });
    }

    private delegate void Editor(ref LayoutGroupData data);

    private LayoutGroupData Get()
    {
      var data = new LayoutGroupData();
      unsafe { InternalCalls.LayoutGroup_Get(UUID, IsVertical, &data); }
      return data;
    }

    private void Edit(Editor edit)
    {
      var data = Get();
      edit(ref data);
      unsafe { InternalCalls.LayoutGroup_Set(UUID, IsVertical, &data); }
    }

  } // class LayoutGroup

  /// <summary>A layout group that places children in a row.</summary>
  public class HorizontalLayoutGroup : LayoutGroup
  {
    private protected override bool IsVertical => false;
  } // class HorizontalLayoutGroup

  /// <summary>A layout group that places children in a column.</summary>
  public class VerticalLayoutGroup : LayoutGroup
  {
    private protected override bool IsVertical => true;
  } // class VerticalLayoutGroup

} // namespace Sbx.Core.UI
