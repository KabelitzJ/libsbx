using Sbx.Managed.Interop;

namespace Sbx.Core
{
  /// <summary>Information about the open project.</summary>
  public static class Project
  {
    /// <summary>Absolute path of the active project's assets directory: for reading a script's own data files (System.IO) that aren't engine assets.</summary>
    public static string AssetsDirectory
    {
      get
      {
        var assetsDirectoryUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
        unsafe { while (!assetsDirectoryUtf8.Fits(InternalCalls.Project_GetAssetsDirectory(assetsDirectoryUtf8.Buffer))) { } }
        return assetsDirectoryUtf8.ToString();
      }
    }
  } // class Project
} // namespace Sbx.Core
