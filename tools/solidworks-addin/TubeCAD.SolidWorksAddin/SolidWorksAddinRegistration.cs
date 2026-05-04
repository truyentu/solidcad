using Microsoft.Win32;
using System;

namespace TubeCAD.SolidWorksAddin
{
    internal static class SolidWorksAddinRegistration
    {
        private const string Title = "TubeCAD";
        private const string Description = "Export SolidWorks tube payloads to TubeCAD straight STEP";
        private const string ShortProgIdAlias = "TubeCAD.SolidWorksAddin";

        public static void Register(Guid addinGuid)
        {
            using (RegistryKey addinKey = Registry.CurrentUser.CreateSubKey($@"Software\SolidWorks\AddIns\{{{addinGuid}}}"))
            {
                if (addinKey == null)
                {
                    return;
                }

                addinKey.SetValue(null, 1);
                addinKey.SetValue("Title", Title);
                addinKey.SetValue("Description", Description);
            }

            using (RegistryKey startupKey = Registry.CurrentUser.CreateSubKey($@"Software\SolidWorks\AddInsStartup\{{{addinGuid}}}"))
            {
                startupKey?.SetValue(null, 0);
            }

            using (RegistryKey progIdKey = Registry.ClassesRoot.CreateSubKey(ShortProgIdAlias))
            {
                progIdKey?.SetValue(null, "TubeCAD.SolidWorksAddin.SwAddin");
            }

            using (RegistryKey clsidKey = Registry.ClassesRoot.CreateSubKey($@"{ShortProgIdAlias}\CLSID"))
            {
                clsidKey?.SetValue(null, $"{{{addinGuid}}}");
            }
        }

        public static void Unregister(Guid addinGuid)
        {
            Registry.CurrentUser.DeleteSubKeyTree($@"Software\SolidWorks\AddIns\{{{addinGuid}}}", false);
            Registry.CurrentUser.DeleteSubKeyTree($@"Software\SolidWorks\AddInsStartup\{{{addinGuid}}}", false);
            Registry.ClassesRoot.DeleteSubKeyTree(ShortProgIdAlias, false);
        }
    }
}
