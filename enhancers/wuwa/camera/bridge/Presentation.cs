// SPDX-License-Identifier: MIT
using System;
using System.Collections;
using System.Collections.Generic;
using System.Reflection;
using System.Runtime.InteropServices;
using E = System.Linq.Expressions.Expression;

namespace WuWaEnhancer {
public static class Presentation {
    const BindingFlags Static=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Static;
    const BindingFlags Instance=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Instance;
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    delegate int Control(int flags,IntPtr sizes,IntPtr window,ref int selection);
    static readonly Control callback=Apply;
    static Type menu;
    static WindowedModes modes;
    static WindowedResolutions picker;
    static MovementPrompt prompt;
    static Func<int> mechState;

    public static IntPtr BuildWithDisplayState(Type type) {
        if(type?.FullName!="MenuModel")return IntPtr.Zero;
        menu=type;
        return Marshal.GetFunctionPointerForDelegate(callback);
    }

    // Only read existing game state. No controller creation or event subscriptions.
    static Func<bool> BindMechHover(Assembly assembly,Type team) {
        // MechaHudHandle.RefreshCurMoveMode distinguishes hover from jet flight.
        var generated=Array.Find(AppDomain.CurrentDomain.GetAssemblies(),a=>a.GetName().Name=="Aki.Generated");
        var definitions=generated?.GetType("GameplayTagDefine");
        var tags=definitions?.GetProperty("EGameplayTagId",Static)?.GetValue(null) as IReadOnlyDictionary<string,int>;
        if(tags==null || !tags.TryGetValue("行为状态.动作状态.机甲悬浮",out int hover))return null;
        var component=assembly.GetType("BaseTagComponent",true);
        var handle=E.Variable(team.GetProperty("GetCurrentEntity",Instance).PropertyType);
        var entity=E.Field(handle,"Entity");
        var get=entity.Type.GetMethod("GetComponent",Instance,null,Type.EmptyTypes,null).MakeGenericMethod(component);
        var tag=E.Variable(component);
        var has=component.GetMethod("HasTag",Instance,null,new[]{typeof(int)},null);
        return E.Lambda<Func<bool>>(E.Block(new[]{handle,tag},
            E.Assign(handle,E.Property(E.Property(null,team,"Instance"),"GetCurrentEntity")),
            E.AndAlso(E.ReferenceNotEqual(handle,E.Constant(null,handle.Type)),
                E.AndAlso(E.ReferenceNotEqual(entity,E.Constant(null,entity.Type)),
                    E.Block(E.Assign(tag,E.Call(entity,get)),E.AndAlso(E.ReferenceNotEqual(tag,E.Constant(null,component)),
                        E.Call(tag,has,E.Constant(hover)))))))).Compile();
    }

    static Func<int> BindMechState() {
        var assembly=menu.Assembly;
        var team=assembly.GetType("SceneTeamModel",true);
        var helper=assembly.GetType("MechaFunctionHelper",true);
        var controller=assembly.GetType("FormationDataController",true);
        var current=E.Property(null,team,"Instance");
        var formation=E.Variable(controller);
        var mounted=E.AndAlso(E.ReferenceNotEqual(current,E.Constant(null,team)),
            E.Call(helper.GetMethod("CurrentIsOnMecha",Static,null,Type.EmptyTypes,null)));
        E flying=E.Call(helper.GetMethod("IsMechaFlying",Static,null,Type.EmptyTypes,null));
        try {
            var hover=BindMechHover(assembly,team);
            if(hover!=null)flying=E.OrElse(flying,E.Invoke(E.Constant(hover)));
        } catch { /* Older builds may only expose the jet flight helper. */ }
        var fighting=E.Block(new[]{formation},E.Assign(formation,E.Property(null,controller,"Instance")),
            E.AndAlso(E.ReferenceNotEqual(formation,E.Constant(null,controller)),E.Property(formation,"GlobalIsInFight")));
        return E.Lambda<Func<int>>(E.Condition(mounted,E.Or(
            E.Condition(flying,E.Constant(8),E.Constant(0)),
            E.Condition(fighting,E.Constant(16),E.Constant(0))),E.Constant(0))).Compile();
    }

    // Only on the verified game thread. Low bits are failures / mode requests, then flight and combat.
    static int Apply(int flags,IntPtr sizes,IntPtr window,ref int selection) {
        if((flags&1)==0)StartupResolution.Finish();
        int failed=0;
        try {
            if((flags&1)!=0 && modes==null)modes=new WindowedModes();
            modes?.Update((flags&1)!=0);
            if(modes!=null && modes.Active && picker==null)
                picker=new WindowedResolutions(menu.Assembly,modes.windowed,selection);
            if(picker!=null) {
                if(picker.Update((flags&1)!=0,modes.Active,sizes,window,modes.Stock))failed|=4;
                selection=picker.Selection;
            }
        } catch {failed|=1;}
        try {
            if((flags&2)!=0 && prompt==null)prompt=new MovementPrompt();
            prompt?.Update((flags&2)!=0);
        } catch {failed|=2;}
        if((flags&4)!=0) {
            if(mechState==null) {
                try { mechState=BindMechState(); }
                catch { mechState=()=>0; }
            }
            try { return failed|mechState(); } catch {}
        }
        return failed;
    }

    internal sealed class WindowedModes {
        readonly FieldInfo model,renderer,allowed,x,y;
        readonly MethodInfo list;
        internal readonly Func<bool> windowed;
        internal bool Active => owner!=null;
        internal readonly HashSet<WindowedResolutions.Size> Stock=new HashSet<WindowedResolutions.Size>();
        object owner,source;
        List<int> original,expanded;

        internal WindowedModes() {
            var device=menu.Assembly.GetType("GameSettingsDeviceRender",true);
            model=menu.GetField("_Instance",Static);
            renderer=device.GetField("_instance",Static);
            allowed=menu.GetField("AllowResolutionList",Instance);
            list=device.GetMethod("GetResolutionList",Instance,null,Type.EmptyTypes,null);
            var pair=list.ReturnType.GetGenericArguments()[0];
            x=pair.GetField("X",Instance);
            y=pair.GetField("Y",Instance);
            if(model.FieldType!=menu || renderer.FieldType!=device || allowed.FieldType!=typeof(List<int>) ||
               pair.FullName!="UnrealEngine.FIntPoint" || list.ReturnType!=typeof(List<>).MakeGenericType(pair) ||
               x.FieldType!=typeof(int) || y.FieldType!=typeof(int))throw new InvalidOperationException();

            windowed=BindWindowed(pair);
        }

        internal static Func<bool> BindWindowed(Type pair) {
            var settings=pair.Assembly.GetType("UnrealEngine.UGameUserSettings",true);
            var get=settings.GetMethod("GetGameUserSettings",Static,null,Type.EmptyTypes,null);
            var mode=settings.GetMethod("GetFullscreenMode",Instance,null,Type.EmptyTypes,null);
            var kind=mode.ReturnType.GetGenericArguments()[0];
            if(get.ReturnType!=settings || kind.FullName!="UnrealEngine.EWindowMode" ||
               mode.ReturnType.GetGenericTypeDefinition().FullName!="UnrealEngine.TEnumAsByte`1")throw new InvalidOperationException();
            var value=E.Variable(settings);
            return E.Lambda<Func<bool>>(E.Block(new[]{value},E.Assign(value,E.Call(get)),
                E.AndAlso(E.ReferenceNotEqual(value,E.Constant(null,settings)),
                    E.Equal(E.Convert(E.Call(value,mode),kind),E.Constant(Enum.Parse(kind,"Windowed"),kind))))).Compile();
        }

        internal void Update(bool enabled) {
            var target=enabled?model.GetValue(null):null;
            var device=target==null?null:renderer.GetValue(null);
            var current=target==null?null:(List<int>)allowed.GetValue(target);
            bool active=device!=null && current!=null && windowed();
            if(owner!=null) {
                if(active && ReferenceEquals(target,owner) && ReferenceEquals(source,device) && ReferenceEquals(current,expanded))return;
                if(ReferenceEquals(allowed.GetValue(owner),expanded))allowed.SetValue(owner,original);
                owner=source=null;
                original=expanded=null;
                if(active)current=(List<int>)allowed.GetValue(target);
            }
            if(!active || (current.Count&1)!=0)return;
            // ResolutionListView compares float aspect ratios. Keep the game's
            // complete mode list, ordering and saved indexes under its control.
            var entries=(IList)list.Invoke(device,null);
            if(entries==null || entries.Count==0 || entries.Count>4096)return;
            var ratios=new HashSet<float>();
            for(int i=1;i<current.Count;i+=2)if(current[i]>0)ratios.Add((float)current[i-1]/current[i]);
            var copy=new List<int>(current);
            Stock.Clear();
            foreach(var pair in entries) {
                int width=(int)x.GetValue(pair),height=(int)y.GetValue(pair);
                Stock.Add(new WindowedResolutions.Size(width,height));
                if(width<=0 || height<=0 || !ratios.Add((float)width/height))continue;
                copy.Add(width);copy.Add(height);
            }
            if(!ReferenceEquals(allowed.GetValue(target),current))return;
            if(copy.Count==current.Count)copy=current;
            else allowed.SetValue(target,copy);
            owner=target;source=device;original=current;expanded=copy;
        }
    }

    sealed class MovementPrompt {
        readonly FieldInfo instance;
        readonly MethodInfo has,add,remove;
        readonly object[] change,companion;
        object detached;

        internal MovementPrompt() {
            var assembly=menu.Assembly;
            var system=assembly.GetType("CSharpScript.Game.Common.Event.EventSystem",true);
            var battle=assembly.GetType("CSharpScript.Game.Module.BattleUi.BattleUiControl",true);
            var name=assembly.GetType("EEventName",true);
            instance=system.GetField("_instance",Static);
            MethodInfo Operation(string op) {
                var method=system.GetMethod(op,Instance,null,new[]{name,typeof(Delegate)},null);
                if(method.ReturnType!=typeof(bool) || method.IsGenericMethod)throw new InvalidOperationException();
                return method;
            }
            has=Operation("Has");add=Operation("Add");remove=Operation("Remove");
            change=new object[]{Enum.Parse(name,"OnChangeWalkOrRun"),Delegate.CreateDelegate(typeof(Action<bool,bool,bool>),battle,"OnChangeWalkRun")};
            // Both listeners are registered and retired together by BattleUiControl.
            companion=new object[]{Enum.Parse(name,"OnUpdateSceneTeam"),Delegate.CreateDelegate(typeof(Action),battle,"OnFormationLoadCompleted")};
        }

        internal void Update(bool hide) {
            if(!hide && detached==null)return;
            var system=instance.GetValue(null);
            if(!ReferenceEquals(system,detached))detached=null;
            if(system==null || !(bool)has.Invoke(system,companion)){detached=null;return;}
            if((bool)has.Invoke(system,change)) {
                detached=null;
                if(hide && (bool)remove.Invoke(system,change))detached=system;
            } else if(!hide && detached!=null) {
                if(!(bool)add.Invoke(system,change))throw new InvalidOperationException();
                detached=null;
            }
        }
    }
}
}
