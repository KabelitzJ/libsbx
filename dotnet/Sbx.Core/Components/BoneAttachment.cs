using Sbx.Core;
using Sbx.Managed.Interop;

namespace Sbx.Core.Components
{

  /// <summary>
  /// Makes its node follow one joint of the skinned mesh on its parent node, to hold a weapon in a hand or a pack on a back.
  /// The engine overwrites the node's local transform with the joint's pose every frame, so offset the prop with a child node.
  /// </summary>
  public class BoneAttachment : Component
  {

    /// <summary>The joint's name in the parent's skeleton, for example Socket_Hand_R. An unknown name leaves the node where it is.</summary>
    public string? Joint
    {
      get
      {
        var jointUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
        unsafe { while (!jointUtf8.Fits(InternalCalls.BoneAttachment_GetJoint(UUID, jointUtf8.Buffer))) { } }
        return jointUtf8.ToString();
      }
      set
      {
        var valueUtf8 = new Utf8Arg(value, stackalloc byte[Utf8Arg.StackSize]);
        unsafe { InternalCalls.BoneAttachment_SetJoint(UUID, valueUtf8.View); }
      }
    }

  } // public class BoneAttachment

} // namespace Sbx.Core.Components
