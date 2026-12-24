// SPDX-License-Identifier: MIT
using System;
using System.Collections;
using System.Collections.Generic;
using System.Reflection;
using System.Runtime.InteropServices;
using E = System.Linq.Expressions.Expression;

namespace WuWaEnhancer {
// All UI objects belong to one open instance of the game's resolution list.
// Keep synthetic rows out of ResolutionList and out of the saved option IDs.
internal sealed class WindowedResolutions {
    const BindingFlags Instance=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Instance;
    const BindingFlags Static=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Static;
    readonly Func<object> view;
    readonly Func<bool> windowed;
    readonly Func<Size> viewport;
    readonly Type manager,point;
    readonly FieldInfo list,scroll,confirm,selected,x,y;
    readonly MethodInfo get,current,set,request,create,unselect,callback,text,select,close,reset;
    readonly MethodInfo applyResolution,setMode,getToggle,forceToggle,notifySettings;
    readonly PropertyInfo settingsController;
    readonly object windowMode,checkedState;
    object last;
    Session session;
    ResolutionGuard guard;
    ResolutionLabel label;
    Func<object> settingsPage;
    bool enabled,configured;
    Size extra,requested,previous,preferred;
    readonly Func<bool> loadingApplied;
    bool loaded,restorePending,firstActivation=true;
    int? verifyAt;
    internal int Selection=>preferred.Valid ? (preferred.width<<16)|preferred.height : 0;
    int requestedAt;
    HashSet<Size> nativeSizes;
    bool retryReturn,staged;
    Action<bool> completed;
    InputDialog dialog;
    Session editor;
    IntPtr gameWindow;
    int generation;

    // Match Display.List's physical desktop bounds even on a scaled desktop.
    // Read these on confirmation only. The dialog can change monitors while open.
    [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]
    struct MonitorInfo {
        internal int size;
        internal int left,top,right,bottom,workLeft,workTop,workRight,workBottom,flags;
        [MarshalAs(UnmanagedType.ByValTStr,SizeConst=32)] internal string device;
    }

    // Public DEVMODEW layout. Only dmSize and dmPelsWidth/Height are needed.
    [StructLayout(LayoutKind.Explicit,Size=220)]
    struct DisplayMode {
        [FieldOffset(68)] internal ushort size;
        [FieldOffset(172)] internal int width;
        [FieldOffset(176)] internal int height;
    }

    [DllImport("user32.dll")] static extern IntPtr MonitorFromWindow(IntPtr window,uint flags);
    [DllImport("user32.dll",CharSet=CharSet.Unicode,ExactSpelling=true)]
    static extern bool GetMonitorInfoW(IntPtr monitor,ref MonitorInfo info);
    [DllImport("user32.dll",CharSet=CharSet.Unicode,ExactSpelling=true)]
    static extern bool EnumDisplaySettingsW(string device,int index,ref DisplayMode mode);

    [StructLayout(LayoutKind.Sequential)]
    struct Rect {internal int left,top,right,bottom;}
    [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr window,out Rect bounds);

    bool FitsDisplay(Size size)=>FitsDisplay(gameWindow,size);
    internal static bool FitsDisplay(IntPtr gameWindow,Size size) {
        if(gameWindow==IntPtr.Zero)return false;
        var monitor=MonitorFromWindow(gameWindow,2); // MONITOR_DEFAULTTONEAREST
        var info=new MonitorInfo{size=Marshal.SizeOf<MonitorInfo>()};
        var mode=new DisplayMode{size=(ushort)Marshal.SizeOf<DisplayMode>()};
        return monitor!=IntPtr.Zero && GetMonitorInfoW(monitor,ref info) && !string.IsNullOrEmpty(info.device) &&
            EnumDisplaySettingsW(info.device,-1,ref mode) && size.width<=mode.width && size.height<=mode.height;
    }

    static FieldInfo Field(Type type,string name) {
        for(var t=type;t!=null;t=t.BaseType) {
            var field=t.GetField(name,Instance|BindingFlags.DeclaredOnly);
            if(field!=null)return field;
        }
        throw new MissingFieldException(type.FullName,name);
    }

    internal WindowedResolutions(Assembly assembly,Func<bool> inWindow,int selection) {
        preferred=new Size(selection>>16,selection&0xffff);
        // OnOpenLoading reapplies the game's saved mode ID before setting this flag.
        // Read the existing manager only. Its Instance property can create one.
        var settings=assembly.GetType("GameSettingsManager");
        var instance=settings?.GetField("_instance",Static);
        var applied=settings?.GetField("IsGameSettingsAppliedOnOpenLoading",Instance);
        if(instance!=null && instance.FieldType==settings && applied?.FieldType==typeof(bool)) {
            var owner=E.Variable(settings);
            loadingApplied=E.Lambda<Func<bool>>(E.Block(new[]{owner},E.Assign(owner,E.Field(null,instance)),
                E.AndAlso(E.ReferenceNotEqual(owner,E.Constant(null,settings)),E.Field(owner,applied)))).Compile();
        }
        windowed=inWindow;
        var controller=assembly.GetType("GameSettingsController");
        settingsController=controller?.GetProperty("Instance",Static);
        notifySettings=controller?.GetMethod("OnGameUserSettingsUINeedsUpdate",Instance,null,Type.EmptyTypes,null);
        manager=assembly.GetType("CSharpScript.Game.Ui.UiManager",true);
        var type=assembly.GetType("CSharpScript.Game.Module.Menu.SubViews.ResolutionListView",true);
        view=UiExtras.ViewReader(manager,type,"ResolutionListView");
        list=Field(type,"ResolutionList");
        scroll=Field(type,"ScrollView");
        confirm=Field(type,"ConfirmButton");
        selected=Field(type,"SelectedToggle");
        point=list.FieldType.GetElementType();
        var user=point.Assembly.GetType("UnrealEngine.UGameUserSettings",true);
        x=Field(point,"X");y=Field(point,"Y");
        try { viewport=BindViewport(assembly,point.Assembly); } catch (Exception) { /* Optional display binding. */ }
        get=user.GetMethod("GetGameUserSettings",Static,null,Type.EmptyTypes,null);
        current=user.GetMethod("GetScreenResolution",Instance,null,Type.EmptyTypes,null);
        set=user.GetMethod("SetScreenResolution",Instance,null,new[]{point},null);
        request=point.Assembly.GetType("UnrealEngine.UKuroStaticLibrary",true)
            .GetMethod("SetConsoleVariableWithCurrentPriority_String",Static,null,new[]{typeof(string),typeof(string)},null);
        applyResolution=user.GetMethod("ApplyResolutionSettings",Instance,null,new[]{typeof(bool)},null);
        var mode=point.Assembly.GetType("UnrealEngine.EWindowMode",true);
        windowMode=Enum.Parse(mode,"Windowed");
        setMode=user.GetMethod("SetFullscreenMode",Instance,null,new[]{mode},null);
        create=type.GetMethod("CreateToggle",Instance|BindingFlags.DeclaredOnly);
        select=type.BaseType.GetMethod("DoSelected",Instance);
        getToggle=create.ReturnType.GetMethod("GetExtendToggle",Instance,null,new[]{typeof(int)},null);
        var state=select.GetParameters()[1].ParameterType;
        if(state.FullName!="UnrealEngine.EToggleState" || setMode==null)throw new MissingMethodException();
        checkedState=Enum.ToObject(state,1);
        forceToggle=getToggle.ReturnType.GetMethod("SetToggleStateForce",Instance,null,
            new[]{state,typeof(bool),typeof(bool),typeof(bool)},null);
        reset=type.GetMethod("InitScrollViewData",Instance|BindingFlags.DeclaredOnly);
        unselect=create.ReturnType.GetMethod("UnSelect",Instance);
        callback=create.ReturnType.GetMethod("SetSelectedCallBack",Instance);
        text=create.ReturnType.GetMethod("SetMainRawText",Instance,null,new[]{typeof(string)},null);
        close=type.BaseType.GetMethod("DoClose",Instance);
        if(point.FullName!="UnrealEngine.FIntPoint" || current.ReturnType!=point || get.ReturnType!=user ||
            set==null || request==null || select==null || close==null || reset==null ||
            unselect==null || text==null || callback==null)throw new MissingMethodException();
    }

    // The viewport signals that the game world is ready for startup handoff.
    static Func<Size> BindViewport(Assembly game,Assembly engine) {
        var world=game.GetType("GlobalData",true).GetProperty("World",Static);
        var dimensions=engine.GetType("UnrealEngine.UWidgetLayoutLibrary",true)
            .GetMethod("GetViewportSize",Static,null,new[]{engine.GetType("UnrealEngine.UObject",true)},null);
        if(world?.PropertyType.FullName!="UnrealEngine.UWorld" ||
           dimensions?.ReturnType.FullName!="UnrealEngine.FVector2D")return null;
        var context=E.Variable(world.PropertyType);
        var size=E.Variable(dimensions.ReturnType);
        var pixels=E.New(typeof(Size).GetConstructor(Instance,null,new[]{typeof(int),typeof(int)},null),
            E.Convert(E.Field(size,"X"),typeof(int)),E.Convert(E.Field(size,"Y"),typeof(int)));
        return E.Lambda<Func<Size>>(E.Block(new[]{context,size},E.Assign(context,E.Property(null,world)),
            E.Condition(E.ReferenceEqual(context,E.Constant(null,context.Type)),E.Default(typeof(Size)),
                E.Block(E.Assign(size,E.Call(dimensions,context)),pixels)))).Compile();
    }

    [DllImport("user32.dll")] static extern bool IsIconic(IntPtr window);

    // Unreal can publish the requested viewport before Windows resizes the client.
    Size DisplayedSize() {
        if(gameWindow==IntPtr.Zero || IsIconic(gameWindow) || !GetClientRect(gameWindow,out var r))return default;
        return new Size(r.right-r.left,r.bottom-r.top);
    }

    bool ViewportReady() {
        try { return viewport==null || viewport().Valid; } catch { return false; }
    }

    // Request Windows modes only once the game has populated a new list.
    internal bool Update(bool feature,bool active,IntPtr sizes,IntPtr window,HashSet<Size> modes) {
        bool replaced=gameWindow!=window;
        if(active) {
            bool applied=loadingApplied!=null && loadingApplied();
            if(preferred.Valid && (firstActivation || (applied && !loaded))) {
                restorePending=true;
                // The native resize can land after the settings flag changes.
                // Recheck once, then leave ordinary window resizing alone.
                verifyAt=unchecked(Environment.TickCount+1000);
            } else if(verifyAt.HasValue && unchecked(Environment.TickCount-verifyAt.Value)>=0) {
                verifyAt=null;
                if(!requested.Valid && editor==null)restorePending=true;
            } else if(!enabled && extra.Valid && extra.Same(preferred))restorePending=true;
            loaded=applied;
            firstActivation=false;
        } else {
            verifyAt=null;
            if(!feature)restorePending=false;
        }
        nativeSizes=modes;
        if((enabled && !active) || replaced)++generation;
        gameWindow=window;
        configured=feature;
        enabled=active;
        var target=last!=null || active ? view() : null;
        if(editor!=null)editor.CheckDialog(target);
        if(!active || replaced) {
            if(!feature)extra=default;
            if(requested.Valid)Finish(false);
            if(!extra.Valid)guard?.Restore();
        }
        if(!active || replaced || !ReferenceEquals(target,last)) {
            var previousSession=session;
            session=null;last=null;
            if(previousSession!=null) {
                previousSession.Detach(ReferenceEquals(target,previousSession.owner));
                if(requested.Valid && editor==null && completed!=null)Finish(false);
            }
        }
        if(!active)return false;
        if(requested.Valid)CheckResize();
        if(restorePending && !requested.Valid && window!=IntPtr.Zero && editor==null && target==null) {
            var actual=DisplayedSize();
            if(actual.Valid && ViewportReady()) {
                restorePending=false;
                if(FitsDisplay(preferred)) {
                    var stored=Read(current.Invoke(get.Invoke(null,null),null));
                    if(!actual.Same(preferred) || !stored.Same(preferred))Request(preferred,null);
                    else if(!nativeSizes.Contains(preferred)) {
                        (guard??=new ResolutionGuard(this)).Protect(preferred);
                        extra=preferred;
                    }
                }
            }
        }
        // Keep the early guard until a real viewport has been checked or
        // the player opens the picker. Never compete with manual selection.
        if(!restorePending || target!=null)StartupResolution.Finish();
        // The parent can be visible again while the closing picker is still registered.
        try { (label??=new ResolutionLabel(this)).Refresh(); } catch {}
        if(target==null)return false;
        if(ReferenceEquals(target,last)) {
            session?.RefreshSelection();
            return false;
        }
        var stock=list.GetValue(target) as Array;
        if(stock==null || stock.Length==0 || stock.Length>4096 ||
           scroll.GetValue(target)==null || confirm.GetValue(target)==null)return false;
        if(sizes==IntPtr.Zero)return true;
        var data=Marshal.PtrToStringAnsi(sizes);
        if(string.IsNullOrEmpty(data))return false;
        last=target;
        session=new Session(this,target,stock,data.Split('#'));
        return false;
    }

    // Login and gameplay register the same settings prefab under different names.
    // Share the lookup, never the page instance, across the label and input dialog.
    Func<object> SettingsReader(Type page) {
        if(settingsPage!=null)return settingsPage;
        var gameplay=UiExtras.ViewReader(manager,page,"MenuView");
        var names=manager.GetMethod("GetViewByName",Instance).GetParameters()[0].ParameterType;
        var login=names.GetField("MenuViewPopView",Static)!=null
            ?UiExtras.ViewReader(manager,page,"MenuViewPopView"):null;
        var closing=Field(page,"IsClosing");
        settingsPage=()=>{
            var current=login?.Invoke();
            if(current!=null && !(bool)closing.GetValue(current))return current;
            current=gameplay();
            return current!=null && !(bool)closing.GetValue(current)?current:null;
        };
        return settingsPage;
    }

    // WuWa rebuilds the caption from a fullscreen ID. Windowed sizes can
    // have no such ID. Only touch the currently bound, visible resolution row.
    sealed class ResolutionLabel {
        readonly WindowedResolutions ui;
        readonly Func<object> menu;
        readonly Type button;
        readonly FieldInfo scroll,map,item,data;
        readonly PropertyInfo function;
        readonly object resolution;
        readonly MethodInfo getText,read,write,visible;
        Size previous;
        string caption;

        internal ResolutionLabel(WindowedResolutions ui) {
            this.ui=ui;
            var assembly=ui.manager.Assembly;
            var page=assembly.GetType("CSharpScript.Game.Module.Menu.MenuView");
            button=assembly.GetType("CSharpScript.Game.Module.Menu.Views.MenuScrollSettingButtonItem");
            if(page==null || button==null)return;
            visible=button.GetMethod("IsUiActiveInHierarchy",Instance,null,Type.EmptyTypes,null);
            scroll=Field(page,"ScrollView");
            map=Field(scroll.FieldType,"ScrollItemMap");
            item=Field(map.FieldType.GetGenericArguments()[1],"CurrentItem");
            data=Field(button,"Data");
            function=data.FieldType.GetProperty("FunctionId",Instance);
            if(function?.PropertyType.FullName!="EFunction")return;
            resolution=Enum.Parse(function.PropertyType,"RESOLUTION");
            getText=button.GetMethod("GetText",Instance,null,new[]{typeof(int)},null);
            if(getText?.ReturnType.FullName!="UnrealEngine.UUIText")return;
            read=getText.ReturnType.GetMethod("GetText",Instance,null,Type.EmptyTypes,null);
            write=getText.ReturnType.GetMethod("SetText",Instance,null,new[]{typeof(string),typeof(bool)},null);
            if(read?.ReturnType==typeof(string) && write!=null)
                menu=ui.SettingsReader(page);
        }

        bool UpdateRow(object row) {
            if(!button.IsInstanceOfType(row))return false;
            var config=data.GetValue(row);
            if(config==null || !resolution.Equals(function.GetValue(config)) ||
               (visible!=null && !(bool)visible.Invoke(row,null)))return false;
            var text=getText.Invoke(row,new object[]{2});
            if(text==null)return false;
            var actual=ui.DisplayedSize();
            if(!actual.Valid)return true;
            if(previous.width!=actual.width || previous.height!=actual.height) {
                previous=actual;
                caption=actual.ToString();
            }
            if(!string.Equals(read.Invoke(text,null) as string,caption,StringComparison.OrdinalIgnoreCase))
                write.Invoke(text,new object[]{caption,true});
            return true;
        }

        internal void Refresh() {
            // A recycled row can still say it is active after a new menu opens.
            // Resolve through the current page's small set of instantiated rows.
            var page=menu?.Invoke();
            if(page==null)return;
            var layout=scroll.GetValue(page);
            if(layout==null || !(map.GetValue(layout) is IDictionary rows))return;
            foreach(var container in rows.Values)
                if(container!=null && UpdateRow(item.GetValue(container)))return;
        }
    }

    internal struct Size {
        internal int width,height;
        internal Size(int x,int y){width=x;height=y;}
        // Below the game's minimum window, Windows can deliver a different
        // client size. Its unknown ID would then reset the display to mode 0.
        internal bool Same(Size other)=>width==other.width && height==other.height;
        internal static readonly Size Minimum=new Size{width=800,height=600};
        internal bool Valid => width>=Minimum.width && height>=Minimum.height && width<=16384 && height<=16384;
        public override string ToString()=>width+"x"+height;
        internal static Size Parse(string value) {
            Size size=default;
            var parts=value?.Trim().Split('x','X','×','*');
            if(parts==null || parts.Length!=2 || !int.TryParse(parts[0],out size.width) ||
               !int.TryParse(parts[1],out size.height))return default;
            return size;
        }
    }

    Size Read(object value)=>new Size{width=(int)x.GetValue(value),height=(int)y.GetValue(value)};

    // WuWa maps a window resize back to a fullscreen mode ID. An unlisted
    // size returns -1, which ApplyResolution clamps to the largest mode.
    // Also reject the automatic replay of a stale ID if the window already
    // has the verified preference. Always forward explicit menu selections.
    sealed class ResolutionGuard {
        readonly WindowedResolutions ui;
        readonly object setting;
        readonly PropertyInfo callback;
        readonly Delegate original,filtered;
        readonly int thread=Environment.CurrentManagedThreadId;
        Size requested;

        internal ResolutionGuard(WindowedResolutions ui) {
            this.ui=ui;
            var assembly=ui.manager.Assembly;
            var definitions=assembly.GetType("GameSettingsDefine",true);
            var settings=(IDictionary)definitions.GetField("function2GameSettings",Static).GetValue(null);
            var resolution=Enum.Parse(assembly.GetType("EFunction",true),"RESOLUTION");
            setting=settings[resolution];
            var type=assembly.GetType("GameSettings",true);
            if(!type.IsInstanceOfType(setting) || !resolution.Equals(type.GetProperty("GameSettingId",Instance).GetValue(setting)))
                throw new InvalidOperationException();
            callback=type.GetProperty("ApplyCallback",Instance);
            var reason=assembly.GetType("EGameSettingsApplyReason",true);
            var signature=typeof(Func<,,>).MakeGenericType(typeof(int),reason,typeof(bool));
            if(!callback.CanWrite || callback.PropertyType!=signature)throw new InvalidOperationException();
            original=(Delegate)callback.GetValue(setting);
            var index=E.Parameter(typeof(int));
            var source=E.Parameter(reason);
            var invalid=E.AndAlso(E.Equal(index,E.Constant(-1)),
                E.Equal(source,E.Constant(Enum.Parse(reason,"AnyTime"),reason)));
            var automatic=E.OrElse(
                E.Equal(source,E.Constant(Enum.Parse(reason,"WhenGameStart"),reason)),
                E.Equal(source,E.Constant(Enum.Parse(reason,"WhenLoading"),reason)));
            var reject=E.AndAlso(E.OrElse(invalid,automatic),
                E.Call(E.Constant(this),typeof(ResolutionGuard).GetMethod(nameof(Matches),Instance),automatic));
            filtered=E.Lambda(signature,E.AndAlso(E.Not(reject),E.Invoke(E.Constant(original,signature),index,source)),
                index,source).Compile();
        }

        bool Matches(bool automatic) {
            if(!requested.Valid || !ui.configured || Environment.CurrentManagedThreadId!=thread)return false;
            try {
                if(!ui.windowed())return false;
                var size=ui.Read(ui.current.Invoke(ui.get.Invoke(null,null),null));
                if(automatic)return requested.Same(ui.preferred) && size.Same(requested) && ui.FitsDisplay(requested);
                return size.Valid && (size.Same(requested) || size.Same(ui.extra) ||
                    (ui.requested.Valid && size.Same(ui.DisplayedSize())));
            } catch {return false;}
        }

        internal void Protect(Size size) {
            var installed=callback.GetValue(setting);
            if(ReferenceEquals(installed,original))callback.SetValue(setting,filtered);
            else if(!ReferenceEquals(installed,filtered))throw new InvalidOperationException();
            requested=size;
        }

        internal void Restore() {
            if(!requested.Valid)return;
            requested=default;
            if(ReferenceEquals(callback.GetValue(setting),filtered))callback.SetValue(setting,original);
        }
    }

    void SetSize(object settings,Size size) {
        var value=Activator.CreateInstance(point);
        x.SetValue(value,size.width);y.SetValue(value,size.height);
        set.Invoke(settings,new[]{value});
    }

    // Keep the startup path separate. For a picker choice apply only the
    // resolution, without reapplying unrelated game settings or command-line flags.
    bool Request(Size size,Action<bool> done) {
        if(requested.Valid || !enabled || !size.Valid || !windowed() || !FitsDisplay(size))return false;
        var settings=get.Invoke(null,null);
        if(settings==null)return false;
        previous=Read(current.Invoke(settings,null));
        (guard??=new ResolutionGuard(this)).Protect(size);
        requested=size;
        requestedAt=Environment.TickCount;
        retryReturn=done==null;
        completed=done;
        if(done!=null)verifyAt=null;
        try {
            setMode.Invoke(settings,new[]{windowMode});
            staged=done!=null && applyResolution?.ReturnType==typeof(void);
            if(staged) {
                SetSize(settings,size);
                applyResolution.Invoke(settings,new object[]{false});
            } else request.Invoke(null,new object[]{"r.SetRes",size.ToString()+"w"});
            return true;
        } catch {
            completed=null;
            Finish(false);
            return false;
        }
    }

    void CheckResize() {
        var actual=DisplayedSize();
        var elapsed=unchecked(Environment.TickCount-requestedAt);
        bool match=actual.Same(requested);
        // A display-mode transition may consume the first resize while it
        // reapplies its own ID. Only automatic restores get a single retry.
        if(!match && elapsed<2000) {
            if(retryReturn && elapsed>=500) {
                retryReturn=false;
                if(FitsDisplay(requested) && windowed())
                    request.Invoke(null,new object[]{"r.SetRes",requested.ToString()+"w"});
            }
            return;
        }
        bool ok=false;
        try {
            var settings=get.Invoke(null,null);
            var stored=Read(current.Invoke(settings,null));
            if(!actual.Valid || !FitsDisplay(actual) || !windowed())return;
            // Do not undo a later, unrelated change made by the game.
            if(!stored.Same(previous) && !stored.Same(requested) && !stored.Same(actual)
                && !(completed==null && nativeSizes.Contains(stored)))return;
            if(!stored.Same(actual))SetSize(settings,actual);
            staged=false;
            // Windows can clamp to another unlisted size. Protect its real
            // dimensions from the -1 writeback without accepting the request.
            extra=nativeSizes.Contains(actual)?default:actual;
            ok=match && Read(current.Invoke(settings,null)).Same(actual);
            // Only a confirmed user choice may replace the persisted preference.
            if(ok && completed!=null) {
                preferred=actual;
                restorePending=false;
            }
            // A resize notification can precede SetScreenResolution. Ask the game
            // to reconcile verified stock modes using its own index on the next tick.
            if(ok && !extra.Valid && (!stored.Same(actual) || !previous.Same(actual)) && notifySettings?.ReturnType==typeof(void)) {
                var controller=settingsController?.GetValue(null);
                if(controller!=null)notifySettings.Invoke(controller,null);
            }
        } finally {Finish(ok);}
    }

    void Finish(bool ok) {
        var done=completed;
        completed=null;
        var pending=requested;
        requested=default;
        if(staged) {
            staged=false;
            try {
                var settings=get.Invoke(null,null);
                if(previous.Valid && Read(current.Invoke(settings,null)).Same(pending))SetSize(settings,previous);
            } catch {ok=false;}
        }
        try {
            if(extra.Valid)guard.Protect(extra);
            else guard?.Restore();
        } catch {extra=default;ok=false;}
        done?.Invoke(ok);
    }

    // Resolve these once, and only inspect the input view while our dialog is open.
    sealed class InputDialog {
        internal readonly Func<object> view,menu;
        internal readonly FieldInfo input,menuData;
        internal readonly PropertyInfo tab,shown,device,task;
        internal readonly MethodInfo cancel,resolve,abort;
        internal readonly object info,success,error,invalid;
        internal readonly Type source;

        internal InputDialog(WindowedResolutions ui,Type result) {
            var manager=ui.manager;
            var game=manager.Assembly;
            var panel=game.GetType("CSharpScript.Game.Module.Common.InputView.View.CommonSingleInputView",true);
            view=UiExtras.ViewReader(manager,panel,"CommonSingleInputView");
            input=Field(panel,"InputData");
            shown=panel.GetProperty("IsShowOrShowing",Instance);
            cancel=panel.BaseType.GetMethod("CancelClick",Instance,null,Type.EmptyTypes,null);
            var page=game.GetType("CSharpScript.Game.Module.Menu.MenuView",true);
            menu=ui.SettingsReader(page);
            menuData=Field(page,"MenuViewData");
            tab=menuData.FieldType.GetProperty("MenuViewDataCurMainType",Instance);
            var core=Type.GetType("CSharpScript.Core.Common.Info, Aki.Core",true);
            info=core.GetProperty("Instance",Static).GetValue(null);
            device=core.GetProperty("InputControllerMainType",Instance);

            var code=result.GetGenericArguments()[0];
            if(code.FullName!="Aki.Protocol.ErrorCode")throw new InvalidOperationException();
            source=result.Assembly.GetType("Cysharp.Threading.Tasks.UniTaskCompletionSource`1",true).MakeGenericType(code);
            task=source.GetProperty("Task",Instance);
            resolve=source.GetMethod("TrySetResult",Instance,null,new[]{code},null);
            abort=source.GetMethod("TrySetCanceled",Instance,null,new[]{typeof(System.Threading.CancellationToken)},null);
            if(task?.PropertyType!=result || resolve==null || abort==null || info==null || device==null ||
               tab==null || shown?.PropertyType!=typeof(bool) || cancel==null)throw new MissingMemberException();
            success=Enum.ToObject(code,0);
            error=Enum.ToObject(code,14);
            invalid=Activator.CreateInstance(result,new[]{error});
        }

        internal object CurrentTab(object page)=>tab.GetValue(menuData.GetValue(page));
    }

    sealed class Session {
        readonly WindowedResolutions ui;
        internal readonly object owner;
        readonly object button;
        readonly FieldInfo function;
        readonly Action<int> original,handler;
        readonly Delegate onSelected;
        readonly Dictionary<object,Size> choices=new Dictionary<object,Size>();
        readonly Size maximum,active;
        readonly int generation;
        readonly string title;
        readonly object data;
        bool detached,updating,confirmed;
        readonly int thread=Environment.CurrentManagedThreadId;
        object page,tab,device,source;
        int openedAt;
        object pending,marked;

        internal Session(WindowedResolutions ui,object owner,Array stock,string[] sizes) {
            this.ui=ui;this.owner=owner;
            generation=++ui.generation;
            maximum=Size.Parse(sizes[0]);
            active=ui.DisplayedSize();
            if(!active.Valid)active=ui.Read(ui.current.Invoke(ui.get.Invoke(null,null),null));
            var menu=Field(owner.GetType(),"MenuDataIns").GetValue(owner);
            title=menu?.GetType().GetProperty("FunctionName",Instance)?.GetValue(menu) as string;
            var scroll=ui.scroll.GetValue(owner);
            var layout=Field(scroll.GetType(),"GenericLayout").GetValue(scroll);
            var refresh=Field(layout.GetType(),"RefreshFunction");
            var draw=(Delegate)refresh.GetValue(layout);
            var rebuild=scroll.GetType().GetMethod("RefreshByData",Instance,null,new[]{typeof(IList),typeof(int?)},null);
            button=ui.confirm.GetValue(owner);
            function=Field(button.GetType(),"ButtonFunction");
            original=function.GetValue(button) as Action<int>;
            if(!maximum.Valid || sizes.Length<2 || rebuild==null || draw?.Target!=owner ||
                draw.Method.Name!="DoRefreshScrollView" || original?.Target!=owner || original.Method.Name!="DoConfirm")
                throw new InvalidOperationException();
            handler=Confirm;
            var action=ui.callback.GetParameters()[0].ParameterType;
            var parametersOfSelection=action.GetMethod("Invoke").GetParameters();
            var toggle=E.Parameter(parametersOfSelection[0].ParameterType);
            var state=E.Parameter(parametersOfSelection[1].ParameterType);
            onSelected=E.Lambda(action,E.Call(E.Constant(this),typeof(Session).GetMethod(nameof(Choose),Instance),
                E.Convert(toggle,typeof(object))),toggle,state).Compile();

            // The game enumerates fullscreen modes. Restrict both sources
            // to this monitor and use the current setting for selection.
            var rows=new List<Size>();
            var seen=new HashSet<Size>();
            void Include(Size size) {
                if(size.Valid && size.width<=maximum.width && size.height<=maximum.height && seen.Add(size))
                    rows.Add(size);
            }
            ui.nativeSizes.Clear();
            foreach(var value in stock) {
                var size=ui.Read(value);
                ui.nativeSizes.Add(size);
                Include(size);
            }
            for(int i=1;i<sizes.Length;++i)Include(Size.Parse(sizes[i]));
            Include(active);
            if(rows.Count==0)return;
            rows.Sort((a,b)=>a.width!=b.width?b.width.CompareTo(a.width):b.height.CompareTo(a.height));
            if(!string.IsNullOrEmpty(title)) {
                data=Input();
                if(data!=null)rows.Add(default(Size));
            }

            // Only replace the renderer for this synchronous rebuild.
            // Every row goes through the same windowed selection path.
            var invoke=refresh.FieldType.GetMethod("Invoke");
            var parameters=invoke.GetParameters();
            var datum=E.Parameter(typeof(object));
            var item=E.Parameter(parameters[1].ParameterType);
            var index=E.Parameter(typeof(int));
            var render=E.Lambda(refresh.FieldType,
                E.Block(E.Call(E.Constant(this),typeof(Session).GetMethod(nameof(Add),Instance),
                    E.Convert(datum,typeof(Size)),E.Convert(item,typeof(object))),E.Default(invoke.ReturnType)),
                datum,item,index).Compile();
            function.SetValue(button,handler);
            try {
                refresh.SetValue(layout,render);
                try {
                    ui.selected.SetValue(owner,null);
                    rebuild.Invoke(scroll,new object[]{rows,null});
                }
                finally {if(ReferenceEquals(refresh.GetValue(layout),render))refresh.SetValue(layout,draw);}
            } catch {Detach(true);throw;}
        }

        static string Caption(Size size)=>size.Valid?size.ToString():"Enter custom resolution...";

        void Choose(object toggle) {
            if(detached || confirmed || updating || !choices.ContainsKey(toggle))return;
            updating=true;
            try {
                ui.select.Invoke(owner,new[]{toggle,ui.checkedState});
                pending=toggle;
                Mark(toggle);
            } catch {} finally {updating=false;}
        }

        // Recycled buttons can finish their state change after the selection event.
        // Refresh once outside the event and never replay a superseded click.
        internal void RefreshSelection() {
            if(detached || (pending==null && marked==null))return;
            var target=ui.selected.GetValue(owner);
            var requested=pending;
            pending=null;
            updating=true;
            try {
                if(marked!=null && !ReferenceEquals(marked,target))Mark(null);
                if(requested==null || !ReferenceEquals(requested,target))return;
                if(ui.forceToggle!=null) {
                    var widget=ui.getToggle.Invoke(target,new object[]{0});
                    if(widget!=null) {
                        ui.forceToggle.Invoke(widget,new[]{Enum.ToObject(ui.checkedState.GetType(),0),false,false,false});
                        ui.forceToggle.Invoke(widget,new[]{ui.checkedState,false,false,false});
                    }
                }
            } finally {updating=false;}
        }

        // Keep a visible selection even on cloned rows without a working indicator.
        void Mark(object toggle) {
            if(ReferenceEquals(marked,toggle))return;
            if(marked!=null)ui.text.Invoke(marked,new object[]{Caption(choices[marked])});
            marked=toggle;
            if(toggle!=null)ui.text.Invoke(toggle,new object[]{"\u2713  "+Caption(choices[toggle])});
        }

        void Add(Size size,object item) {
            bool chosen=size.Valid && size.width==active.width && size.height==active.height;
            var toggle=ui.create.Invoke(owner,new object[]{item,choices.Count,chosen});
            if(toggle==null)return;
            if(chosen)ui.selected.SetValue(owner,toggle);
            else ui.unselect.Invoke(toggle,null);
            ui.callback.Invoke(toggle,new object[]{onSelected});
            ui.text.Invoke(toggle,new object[]{Caption(size)});
            choices.Add(toggle,size);
            if(chosen)Choose(toggle);
        }

        internal void Detach(bool restore) {
            detached=true;
            if(!ReferenceEquals(function.GetValue(button),handler))return;
            function.SetValue(button,original);
            if(restore && ui.scroll.GetValue(owner)!=null)ui.reset.Invoke(owner,null);
        }

        void Confirm(int id) {
            if(detached || confirmed || generation!=ui.generation || thread!=Environment.CurrentManagedThreadId)return;
            try {
                if(!ReferenceEquals(ui.view(),owner) || !ui.enabled || !ui.windowed() || ui.requested.Valid)return;
                var selected=ui.selected.GetValue(owner);
                if(selected==null || !choices.TryGetValue(selected,out var size))return;
                if(size.Valid) {
                    confirmed=ui.Request(size,ok=>{
                        if(detached || generation!=ui.generation || !ReferenceEquals(ui.view(),owner))return;
                        if(ok)ui.close.Invoke(owner,new object[]{id});
                        else {
                            confirmed=false;
                            var actual=ui.DisplayedSize();
                            foreach(var pair in choices)if(actual.Valid && pair.Value.Same(actual)){Choose(pair.Key);return;}
                            ui.unselect.Invoke(selected,null);
                            ui.selected.SetValue(owner,null);
                            Mark(null);
                        }
                    });
                    return;
                }
                var manager=ui.manager.GetField("_instance",Static).GetValue(null);
                if(manager==null || data==null)return;
                var dialog=ui.dialog;
                page=dialog.menu();
                if(page==null)return;
                tab=dialog.CurrentTab(page);
                device=dialog.device.GetValue(dialog.info);
                var open=ui.manager.GetMethod("OpenView",Instance);
                var name=open.GetParameters()[0].ParameterType.GetField("CommonSingleInputView",Static).GetValue(null);
                confirmed=true;
                ui.close.Invoke(owner,new object[]{id});
                openedAt=Environment.TickCount;
                ui.editor=this;
                open.Invoke(manager,new[]{name,data,null});
            } catch {
                if(ui.editor==this)ui.editor=null;
                try {Detach(true);} catch {}
            }
        }

        // Closing the picker is expected. Its input callback is valid only on
        // this game's thread, for the matching live dialog and settings tab.
        internal bool CheckDialog(object picker) {
            if(ui.editor!=this || thread!=Environment.CurrentManagedThreadId)return false;
            var dialog=ui.dialog;
            object panel=null;
            bool owns=false;
            try {
                panel=dialog.view();
                owns=panel!=null && ReferenceEquals(dialog.input.GetValue(panel),data) && (bool)dialog.shown.GetValue(panel);
                if(ui.enabled && generation==ui.generation && (picker==null || ReferenceEquals(picker,owner)) &&
                   ReferenceEquals(page,dialog.menu()) &&
                   Equals(tab,dialog.CurrentTab(page)) && Equals(device,dialog.device.GetValue(dialog.info)) && ui.windowed()) {
                    if(owns){openedAt=0;return true;}
                    // OpenView finishes asynchronously. Never accept input during this interval.
                    if(openedAt!=0 && unchecked(Environment.TickCount-openedAt)<2000)return false;
                }
            } catch {}
            ui.editor=null;
            if(source!=null)ui.Finish(false);
            if(owns)dialog.cancel.Invoke(panel,null);
            return false;
        }

        object Submit(string value) {
            var dialog=ui.dialog;
            try {
                if(thread!=Environment.CurrentManagedThreadId || ui.editor!=this || source!=null || !CheckDialog(ui.view()))
                    return dialog.invalid;
                var size=Size.Parse(value);
                if(!size.Valid)return dialog.invalid;
                var completion=Activator.CreateInstance(dialog.source);
                var result=dialog.task.GetValue(completion);
                if(!ui.Request(size,Complete))return dialog.invalid;
                source=completion;
                return result;
            } catch {return dialog.invalid;}
        }

        void Complete(bool ok) {
            var completion=source;
            source=null;
            if(ui.editor!=this) {
                ui.dialog.abort.Invoke(completion,new object[]{default(System.Threading.CancellationToken)});
                return;
            }
            if(ok)ui.editor=null;
            ui.dialog.resolve.Invoke(completion,new[]{ok?ui.dialog.success:ui.dialog.error});
        }

        object Input() {
            try {
                var type=ui.manager.Assembly.GetType("CSharpScript.Game.Module.Common.InputView.Model.CommonInputViewData",true);
                var input=Activator.CreateInstance(type);
                var heading=type.GetProperty("TitleTextArgs");
                heading.SetValue(input,Activator.CreateInstance(heading.PropertyType,new object[]{title,Array.Empty<object>()}));
                type.GetProperty("DefaultText").SetValue(input,maximum.ToString());
                type.GetProperty("InputText").SetValue(input,active.ToString());
                type.GetProperty("BottomTipsText").SetValue(input,"Width x Height  ("+Size.Minimum+" - "+maximum+")");
                type.GetProperty("IsCheckNone").SetValue(input,true);
                var property=type.GetProperty("ConfirmFunc");
                var task=property.PropertyType.GetMethod("Invoke").ReturnType;
                ui.dialog??=new InputDialog(ui,task);
                var value=E.Parameter(typeof(string));
                var submit=E.Call(E.Constant(this),typeof(Session).GetMethod(nameof(Submit),Instance),value);
                property.SetValue(input,E.Lambda(property.PropertyType,E.Convert(submit,task),value).Compile());
                return input;
            } catch {return null;}
        }
    }
}
}
