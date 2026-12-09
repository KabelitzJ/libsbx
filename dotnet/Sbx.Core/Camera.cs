using System.Runtime.InteropServices;

using Sbx.Core.Math;
using Sbx.Core.Physics;

namespace Sbx.Core
{

  /** Declaration order matches scenes::camera_projection. */
  public enum CameraProjection
  {
    Perspective = 0,
    Orthographic = 1,
  }

  /** Declaration order matches scenes::camera_clear_mode. */
  public enum CameraClearMode
  {
    /** The environment's sky or background color. */
    Environment = 0,
    /** BackgroundColor, still lit by the environment. */
    Color = 1,
    Transparent = 2,
  }

  /** Declaration order matches scenes::camera_render_mode. */
  public enum CameraRenderMode
  {
    EveryFrame = 0,
    OnDemand = 1,
  }

  /** Mirrors scripting::camera_settings_data: every camera field but the post processing and the target. */
  [StructLayout(LayoutKind.Sequential, Pack = 4)]
  internal struct CameraSettingsData
  {
    public uint Projection;
    public float OrthographicSize;
    public float FovDegrees;
    public float NearPlane;
    public float FarPlane;
    public uint CullingMask;
    public uint RenderShadows;
    public uint ClearMode;
    public Color BackgroundColor;
    public int Priority;
    public Vector4 Rect;
    public uint RenderMode;
  } // struct CameraSettingsData

  /** A camera node's camera: GetComponent<Camera>(), or Camera.Main for the scene's active one. */
  public class Camera : Component
  {

    /** The active scene's active camera. */
    public static Camera Main
    {
      get
      {
        ulong uuid;
        unsafe { uuid = InternalCalls.Camera_GetMain(); }
        return new Camera { UUID = uuid };
      }
    }

    /** Every camera that isn't inactive: those drawing into textures first, then the screen's, each by ascending priority. */
    public static Camera[] AllCameras
    {
      get
      {
        uint count;
        unsafe { count = InternalCalls.Camera_GetAll(null, 0); }

        var uuids = new ulong[count];

        unsafe
        {
          fixed (ulong* pointer = uuids)
          {
            count = System.Math.Min(count, InternalCalls.Camera_GetAll(pointer, (uint)uuids.Length));
          }
        }

        var cameras = new Camera[count];

        for (var index = 0; index < count; ++index)
        {
          cameras[index] = new Camera { UUID = uuids[index] };
        }

        return cameras;
      }
    }

    /** Draws an OnDemand camera into its TargetTexture on the next frame. */
    public void Render()
    {
      unsafe { InternalCalls.Camera_Render(UUID); }
    }

    /** The texture this camera draws into at the texture's size, instead of the screen; null for the screen. */
    public RenderTexture? TargetTexture
    {
      get
      {
        ulong handle;
        unsafe { handle = InternalCalls.Camera_GetTarget(UUID); }
        return RenderTexture.FromHandle(handle) as RenderTexture;
      }
      set
      {
        unsafe { InternalCalls.Camera_SetTarget(UUID, value?.UUID ?? 0); }
      }
    }

    public CameraProjection Projection
    {
      get => (CameraProjection)Settings.Projection;
      set { var settings = Settings; settings.Projection = (uint)value; Settings = settings; }
    }

    /** Half the visible height in world units, for an orthographic camera. */
    public float OrthographicSize
    {
      get => Settings.OrthographicSize;
      set { var settings = Settings; settings.OrthographicSize = value; Settings = settings; }
    }

    public float FovDegrees
    {
      get => Settings.FovDegrees;
      set { var settings = Settings; settings.FovDegrees = value; Settings = settings; }
    }

    public float NearPlane
    {
      get => Settings.NearPlane;
      set { var settings = Settings; settings.NearPlane = value; Settings = settings; }
    }

    public float FarPlane
    {
      get => Settings.FarPlane;
      set { var settings = Settings; settings.FarPlane = value; Settings = settings; }
    }

    public LayerMask CullingMask
    {
      get => new LayerMask(Settings.CullingMask);
      set { var settings = Settings; settings.CullingMask = value.Value; Settings = settings; }
    }

    /** Whether this camera shows the sun's shadows. */
    public bool RenderShadows
    {
      get => Settings.RenderShadows != 0;
      set { var settings = Settings; settings.RenderShadows = value ? 1u : 0u; Settings = settings; }
    }

    public CameraClearMode ClearMode
    {
      get => (CameraClearMode)Settings.ClearMode;
      set { var settings = Settings; settings.ClearMode = (uint)value; Settings = settings; }
    }

    /** The node whose WorldEnvironment this camera uses instead of the scene's, or null for the scene's. */
    public Node? Environment
    {
      get { unsafe { return Node.Get(InternalCalls.Camera_GetEnvironment(UUID)); } }
      set { unsafe { InternalCalls.Camera_SetEnvironment(UUID, value?.UUID ?? 0); } }
    }

    public Color BackgroundColor
    {
      get => Settings.BackgroundColor;
      set { var settings = Settings; settings.BackgroundColor = value; Settings = settings; }
    }

    /** Screen cameras draw in ascending priority, so a higher one lands on top. */
    public int Priority
    {
      get => Settings.Priority;
      set { var settings = Settings; settings.Priority = value; Settings = settings; }
    }

    /** The normalized part of the screen drawn to: X, Y from the top left, then width and height. Ignored with a TargetTexture. */
    public Vector4 Rect
    {
      get => Settings.Rect;
      set { var settings = Settings; settings.Rect = value; Settings = settings; }
    }

    public CameraRenderMode RenderMode
    {
      get => (CameraRenderMode)Settings.RenderMode;
      set { var settings = Settings; settings.RenderMode = (uint)value; Settings = settings; }
    }

    /** The whole post processing, as a copy: read, change, assign back. */
    public PostProcessSettings PostProcess
    {
      get
      {
        PostProcessSettings value;
        unsafe { InternalCalls.Camera_GetPostProcess(UUID, &value); }
        return value;
      }
      set
      {
        unsafe { InternalCalls.Camera_SetPostProcess(UUID, &value); }
      }
    }

    public Ray ScreenPointToRay(Vector2 position)
    {
      Ray ray;
      unsafe { InternalCalls.Camera_ScreenPointToRay(UUID, &ray, &position); }
      return ray;
    }

    /** Inverse of ScreenPointToRay. False, leaving screenPosition at default, if worldPosition is at or behind the camera. */
    public bool WorldToScreenPoint(Vector3 worldPosition, out Vector2 screenPosition)
    {
      Vector2 position;
      bool didProject;
      unsafe { didProject = InternalCalls.Camera_WorldToScreenPoint(UUID, &worldPosition, &position); }
      screenPosition = position;
      return didProject;
    }

    public Vector3 Position
    {
      get => Transform.Position;
      set => Transform.Position = value;
    }

    public Quaternion Rotation
    {
      get => Transform.Rotation;
      set => Transform.Rotation = value;
    }

    public Vector3 Forward => Transform.Forward;

    public Vector3 Right => Transform.Right;

    public Vector3 Up => Transform.Up;

    public Vector3 FlatForward
    {
      get
      {
        var forward = Forward;
        forward.Y = 0.0f;
        return forward.Normalized();
      }
    }

    public Vector3 FlatRight
    {
      get
      {
        var right = Right;
        right.Y = 0.0f;
        return right.Normalized();
      }
    }

    /** The screen size in pixels, which every screen camera's Rect divides. */
    public Vector2 Viewport
    {
      get
      {
        Vector2 viewport;
        unsafe { InternalCalls.Camera_GetViewport(&viewport); }
        return viewport;
      }
    }

    /**
     * Where the screen's top-left corner sits within the window: zero in a standalone build, nonzero in the editor's docked game view.
     * Input.MousePosition() is in window space and canvas coordinates are in screen space, so subtract this before positioning UI at the mouse.
     */
    public Vector2 ViewportOffset
    {
      get
      {
        Vector2 offset;
        unsafe { InternalCalls.Camera_GetViewportOffset(&offset); }
        return offset;
      }
    }

    private Components.Transform Transform => new Components.Transform { UUID = UUID };

    private CameraSettingsData Settings
    {
      get
      {
        CameraSettingsData value;
        unsafe { InternalCalls.Camera_GetSettings(UUID, &value); }
        return value;
      }
      set
      {
        unsafe { InternalCalls.Camera_SetSettings(UUID, &value); }
      }
    }

  } // class Camera

} // namespace Sbx.Core
