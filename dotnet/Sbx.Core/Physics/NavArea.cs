using Sbx.Core;

namespace Sbx.Core.Physics
{

  /// <summary>
  /// Gives the colliders of this node and its children a navigation area when the navmesh is baked.
  /// What an area means is up to the game, which gives each id a cost with <see cref="NavMesh.SetAreaCost"/>.
  /// </summary>
  public class NavArea : Component
  {

    /// <summary>The id of an area that no agent can enter.</summary>
    public const int Blocked = 0;

    /// <summary>The id every walkable surface has without a NavArea.</summary>
    public const int Walkable = 63;

    /// <summary>The area id, 0 to 63. Takes effect at the next bake.</summary>
    public int Area
    {
      get { unsafe { return InternalCalls.NavArea_GetArea(UUID); } }
      set { unsafe { InternalCalls.NavArea_SetArea(UUID, value); } }
    }

  } // class NavArea

} // namespace Sbx.Core.Physics
