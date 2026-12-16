using System.Runtime.InteropServices;

using Sbx.Core;

namespace Sbx.Core.UI
{

  // Mirrors the native interop's layout_element_data field for field (flag as 0/1).
  [StructLayout(LayoutKind.Sequential)]
  internal struct LayoutElementData
  {
    /// <summary>Smallest width, negative means not set.</summary>
    public float MinWidth;
    /// <summary>Smallest height, negative means not set.</summary>
    public float MinHeight;
    /// <summary>Width the element wants, negative means not set.</summary>
    public float PreferredWidth;
    /// <summary>Height the element wants, negative means not set.</summary>
    public float PreferredHeight;
    /// <summary>Share of leftover width, negative means not set.</summary>
    public float FlexibleWidth;
    /// <summary>Share of leftover height, negative means not set.</summary>
    public float FlexibleHeight;
    /// <summary>Whether the parent layout group skips this element.</summary>
    public uint IgnoreLayout;
  }

  /// <summary>
  /// Overrides how a parent layout group sizes this element.
  /// A negative value, the default, means the group uses the element's own content or rect.
  /// </summary>
  public class LayoutElement : Component
  {

    /// <summary>Smallest width, negative means not set.</summary>
    public float MinWidth
    {
      get => Get().MinWidth;
      set => Edit((ref LayoutElementData data) => data.MinWidth = value);
    }

    /// <summary>Smallest height, negative means not set.</summary>
    public float MinHeight
    {
      get => Get().MinHeight;
      set => Edit((ref LayoutElementData data) => data.MinHeight = value);
    }

    /// <summary>Width the element wants, negative means not set.</summary>
    public float PreferredWidth
    {
      get => Get().PreferredWidth;
      set => Edit((ref LayoutElementData data) => data.PreferredWidth = value);
    }

    /// <summary>Height the element wants, negative means not set.</summary>
    public float PreferredHeight
    {
      get => Get().PreferredHeight;
      set => Edit((ref LayoutElementData data) => data.PreferredHeight = value);
    }

    /// <summary>Share of leftover width, negative means not set.</summary>
    public float FlexibleWidth
    {
      get => Get().FlexibleWidth;
      set => Edit((ref LayoutElementData data) => data.FlexibleWidth = value);
    }

    /// <summary>Share of leftover height, negative means not set.</summary>
    public float FlexibleHeight
    {
      get => Get().FlexibleHeight;
      set => Edit((ref LayoutElementData data) => data.FlexibleHeight = value);
    }

    /// <summary>Whether the parent layout group skips this element.</summary>
    public bool IgnoreLayout
    {
      get => Get().IgnoreLayout != 0;
      set => Edit((ref LayoutElementData data) => data.IgnoreLayout = value ? 1u : 0u);
    }

    private delegate void Editor(ref LayoutElementData data);

    private LayoutElementData Get()
    {
      var data = new LayoutElementData();
      unsafe { InternalCalls.LayoutElement_Get(UUID, &data); }
      return data;
    }

    private void Edit(Editor edit)
    {
      var data = Get();
      edit(ref data);
      unsafe { InternalCalls.LayoutElement_Set(UUID, &data); }
    }

  } // class LayoutElement

} // namespace Sbx.Core.UI
