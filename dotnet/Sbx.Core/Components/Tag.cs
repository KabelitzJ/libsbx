using Sbx.Core;
using Sbx.Managed.Interop;

namespace Sbx.Core.Components
{

  /// <summary>The node's name as a component.</summary>
  public class Tag : Component
  {

    /// <summary>The name.</summary>
    public string? Value
    {
      get
      {
        var tagUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
        unsafe { while (!tagUtf8.Fits(InternalCalls.Tag_GetTag(UUID, tagUtf8.Buffer))) { } }
        return tagUtf8.ToString();
      }
      set
      {
        var tagUtf8 = new Utf8Arg(value, stackalloc byte[Utf8Arg.StackSize]);
        unsafe { InternalCalls.Tag_SetTag(UUID, tagUtf8.View); }
      }
    }

    /// <inheritdoc/>
    public override string ToString()
    {
      return Value ?? "[Unknown]";
    }

  } // public class Tag

} // namespace Sbx.Core.Components
