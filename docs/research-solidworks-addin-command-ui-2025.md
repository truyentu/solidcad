# Research: SolidWorks 2025 Add-in Command UI Method

Date: 2026-05-03

## Goal

Verify the correct, low-risk method to load a C# SolidWorks add-in and add a visible command/menu/toolbar entry for TubeCAD in SolidWorks 2025.

## Sources Checked

- Official SolidWorks API Help: `Create CommandManager Tab and Tab Boxes Example (C#)`  
  https://help.solidworks.com/2022/english/api/sldworksapi/Create_CommandManager_Tab_and_Tab_Boxes_Example_CSharp.htm
- Official SolidWorks API Help: `Add Menu and Menu Item Example (C#)`  
  https://help.solidworks.com/2022/english/api/sldworksapi/add_menu_and_menu_item_example_csharp.htm
- Official SolidWorks API Help: `AddCommandItem2 Method (ICommandGroup)`  
  https://help.solidworks.com/2020/English/api/sldworksapi/SolidWorks.interop.sldworks~SolidWorks.interop.sldworks.ICommandGroup~AddCommandItem2.html
- Official SolidWorks API Help: `AddMenuItem5 Method (ISldWorks)`  
  https://help.solidworks.com/2022/english/api/sldworksapi/solidworks.interop.sldworks~solidworks.interop.sldworks.isldworks~addmenuitem5.html
- Official SolidWorks API Help: `GetAddInObject Method (ISldWorks)`  
  https://help.solidworks.com/2012/english/api/sldworksapi/solidworks.interop.sldworks~solidworks.interop.sldworks.isldworks~getaddinobject.html
- Official SolidWorks API Help: `Accessing SOLIDWORKS Add-in Objects`  
  https://help.solidworks.com/2025/English/api/sldworksapiprogguide/Overview/Accessing_Add-ins.htm?id=674478f5d83640a09647f38c889c8719
- Official SolidWorks API Help: `Add-in Icons`  
  https://help.solidworks.com/2023/English/api/sldworksapiprogguide/overview/Add-in_Icons.htm
- Xarial xCAD commands docs, used only as secondary pattern validation  
  https://xcad.xarial.com/extensions/commands/

## Verified Method

### 1. Add-in registration/loading

Use the standard C# add-in pattern:

- Public COM-visible class.
- `ISwAddin.ConnectToSW(object ThisSW, int Cookie)`.
- Store `SldWorks` and cookie.
- Call `SetAddinCallbackInfo2(0, this, cookie)`.
- Register add-in under `HKLM\SOFTWARE\SOLIDWORKS\Addins\{GUID}` for Add-Ins dialog.
- Register startup under `HKCU\Software\SOLIDWORKS\AddInsStartup\{GUID}`.

Our current load path is mostly correct because SolidWorks logs `ConnectToSW done` and the add-in appears checked in Add-Ins.

### 2. `GetAddInObject`

Official docs say `GetAddInObject` accepts a GUID in curly braces or a ProgID. The 2025 "Accessing Add-in Objects" page mainly documents built-in SolidWorks add-ins, while the method page states it can retrieve an object from an add-in DLL.

For debugging our custom add-in, the most deterministic smoke call should use the GUID:

```vb
Set addin = swApp.GetAddInObject("{7C42A60E-7E29-48F2-A7B4-3E2CBB3B4A31}")
```

If this still returns `Nothing` while `ConnectToSW` logs success, keep `GetAddInObject` as a diagnostic only and route UI through normal SolidWorks command callbacks.

### 3. CommandManager toolbar/tab

Official CommandManager sample does these things that our current code does not fully match:

- Uses `SolidWorksTools.SwAddinAttribute` and add-in wizard pattern.
- Assigns icon lists before adding toolbar commands:
  - `LargeIconList`
  - `SmallIconList`
  - `LargeMainIcon`
  - `SmallMainIcon`
- Calls `AddCommandItem2` with a valid image index for toolbar-capable commands.
- Uses `cmdGroup.get_CommandID(cmdIndex)` after `AddCommandItem2`.
- Adds both specific command IDs and `cmdGroup.ToolbarId` to the CommandTabBox.
- Checks whether the command tab already exists and reuses it instead of removing/recreating every load.

Critical official remark: `ImageListIndex = -1` is allowed only for `swMenuItem`. A `swToolbarItem` always needs an icon. Our current command uses `swMenuItem | swToolbarItem` with `ImageListIndex = -1`, so the toolbar/tab path is not compliant and can explain why the command tab is created in logs but invisible/unusable.

### 4. Classic Tools menu

Official menu sample uses:

```csharp
SwApp.AddMenu(swDocPART, "MyMenu", 0);
iSwApp.AddMenuItem5(swDocPART, addinID, "MyMenuItem@MyMenu", 0, "MyMenuCallback", "MyMenuEnableMethod", "My menu item", images);
```

Important details:

- Use `AddMenuItem5`, not older menu item methods, for high-DPI support.
- Use `"ItemName@MenuName"`.
- The official sample expects the result at `Tools > MyMenu`.
- Images are supplied even for menu items in the official sample.
- `AddMenuItem5` documentation says after adding a menu item to the part frame, it does not need to be added again during the current SolidWorks session; SolidWorks displays it when a part document is activated.

Our current fallback uses `AddMenuItem2/3` and also attempts `"@&Tools"`, which is not the official sample pattern. The correct fallback should be `AddMenu("TubeCAD")` plus `AddMenuItem5("Export Straight Tube@TubeCAD", ...)`.

## Root Cause Assessment

Observed facts:

- Add-in is loaded: `ConnectToSW done`.
- Callback info is set: `SetAddinCallbackInfo2=True`.
- Command group creation reports success.
- `AddCommandTab` reports success.
- TubeCAD appears checked in Add-Ins.
- UI command is still not visible.

Most likely root causes:

1. Toolbar command is invalid/incomplete because it is declared as toolbar item without an icon (`ImageListIndex=-1` with `swToolbarItem`).
2. Classic fallback is not using the official `AddMenuItem5("Item@Menu")` pattern.
3. Reusing the same command group ID across experimental builds may leave stale CommandManager layout in SolidWorks user settings. During dev, prefer a new command group ID or explicitly handle previous group data using official registry-aware pattern.
4. `GetAddInObject` is useful but not the main UI path. If it returns `Nothing`, debug with GUID first; do not block menu/toolbar implementation on it.

## Recommended Fix Plan

1. Replace toolbar/menu creation with an official-pattern implementation:
   - Add reference to local `C:\Program Files\SOLIDWORKS Corp\SOLIDWORKS\solidworkstools.dll`.
   - Use `SolidWorksTools.File.BitmapHandler`.
   - Add small/large/main bitmap resources or generate simple local BMP assets.
   - Use `AddCommandItem2(..., imageIndex: 0, ..., swMenuItem | swToolbarItem)`.
   - Use returned `cmdIndex` and `cmdGroup.get_CommandID(cmdIndex)`.
   - Add `cmdGroup.ToolbarId` to command tab box.
2. Replace fallback menu with official `AddMenu` + `AddMenuItem5("Export Straight Tube@TubeCAD", ...)`.
3. Use a new `CommandGroupId` for the next build to avoid stale SolidWorks command registry state during development.
4. Keep `GetAddInObject` smoke as GUID-based diagnostic:
   - `"{7C42A60E-7E29-48F2-A7B4-3E2CBB3B4A31}"`
5. After build/register, verify in this order:
   - Add-Ins dialog checked.
   - `debug_output\solidworks_addin_smoke.log` shows callback and command registration.
   - `Tools > TubeCAD > Export Straight Tube` exists.
   - CommandManager tab/button exists.
   - Button opens `ExportDialog`.

## Implementation Note

Implemented in `ReleaseTask7e`:

- Added `SolidWorksTools` reference.
- Added embedded bitmap resources:
  - `Icons\TubeCadSmall.bmp`
  - `Icons\TubeCadLarge.bmp`
- `SwAddin` now creates temp icon files with `SolidWorksTools.File.BitmapHandler`.
- `AddCommandItem2` now uses image index `0` for `swMenuItem | swToolbarItem`.
- Command tab now receives both the command ID and command-group toolbar ID.
- Classic fallback now uses official-style `AddMenu` + `AddMenuItem5("Export Straight Tube@TubeCAD", ...)`.
- Command group ID changed from previous experimental IDs to `270509` to avoid stale SolidWorks command layout cache.
