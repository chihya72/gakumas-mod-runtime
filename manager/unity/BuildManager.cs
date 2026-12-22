using System;
using System.IO;
using TMPro;
using UnityEditor;
using UnityEditor.Events;
using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;
using Object = UnityEngine.Object;

// No game assemblies, scripts, settings prefabs, fonts or listeners in this bundle.
// The runtime assigns the current menu font before enabling the canvas.
public static class BuildManager {
    static Sprite pill;
    static GameObject pending;
    static Color32 White = new Color32(255,255,255,255), Ink = new Color32(93,93,96,255),
        Accent = new Color32(255,150,65,255), Muted = new Color32(138,138,144,255),
        Line = new Color32(224,224,226,255);

    static RectTransform Box(Transform parent, string name, float x, float y, float w, float h,
                             float ax=0, float ay=1, float bx=0, float by=1) {
        var node = new GameObject(name, typeof(RectTransform));
        node.layer = 5;
        var r = (RectTransform)node.transform;
        r.SetParent(parent, false);
        r.anchorMin = new Vector2(ax,ay);
        r.anchorMax = new Vector2(bx,by);
        r.pivot = new Vector2(0,1);
        r.anchoredPosition = new Vector2(x,-y);
        r.sizeDelta = new Vector2(w,h);
        return r;
    }

    static RectTransform Fill(Transform p, string n, int inset=0) =>
        Box(p,n,inset,inset,-2*inset,-2*inset,0,0,1,1);

    static Image Paint(RectTransform r, Color c, bool round=false, bool hit=false) {
        var image = r.gameObject.AddComponent<Image>();
        image.color = c;
        image.raycastTarget = hit;
        if (round) { image.sprite=pill; image.type=Image.Type.Sliced; }
        return image;
    }

    static void Label(RectTransform r, string value, int size, Color color, bool center=false) {
        var t = r.gameObject.AddComponent<TextMeshProUGUI>();
        t.raycastTarget=false;
        t.richText=false;
        t.fontSize=size;
        t.color=color;
        t.alignment=center ? TextAlignmentOptions.Center : TextAlignmentOptions.MidlineLeft;
        t.textWrappingMode=TextWrappingModes.Normal;
        t.overflowMode=TextOverflowModes.Ellipsis;
        t.text=value;
    }

    static void Action(RectTransform r) {
        var signal = Box(r,"Signal",0,0,0,0).gameObject;
        signal.SetActive(false);
        var b=r.gameObject.AddComponent<Button>();
        b.navigation=new Navigation { mode=Navigation.Mode.None };
        b.targetGraphic=Paint(r, new Color(1,1,1,0),false,true);
        UnityEventTools.AddBoolPersistentListener(b.onClick,signal.SetActive,true);
        UnityEventTools.AddBoolPersistentListener(b.onClick,pending.SetActive,true);
    }

    static void Tab(RectTransform tabs, string name, string label, float x) {
        var tab=Box(tabs,name,0,0,0,0,x,0,x+.5f,1);
        Action(tab);
        Label(Fill(tab,"Label"),label,35,Ink,true);
        var selected=Fill(tab,"Selected");
        Paint(Fill(selected,"Cover",5),White,true);
        Label(Fill(selected,"Label"),label,35,new Color32(240,117,22,255),true);
        Paint(Box(selected,"Bar",60,-7,-120,7,0,0,1,0),Accent);
    }

    static void Page(RectTransform panel, string name) {
        var view=Box(panel,name,45,188,-90,-420,0,0,1,1);
        Paint(view,White,true,true);
        var scroll=view.gameObject.AddComponent<ScrollRect>();
        var viewport=Fill(view,"Viewport",14);
        viewport.gameObject.AddComponent<RectMask2D>();
        scroll.viewport=viewport;
        scroll.content=Box(viewport,"Content",0,0,0,0,0,1,1,1);
        scroll.horizontal=false;
        scroll.movementType=ScrollRect.MovementType.Clamped;
        scroll.scrollSensitivity=55;
    }

    static void Row(RectTransform root) {
        var row=Box(root,"Row",0,0,0,278,0,1,1,1);
        Paint(Box(row,"Line",30,-2,-60,2,0,0,1,0),Line);
        var fallback=Box(row,"Fallback",48,-56,112,112,0,.5f,0,.5f);
        Paint(fallback,new Color32(245,241,236,255),true);
        Label(Fill(fallback,"Label"),"",30,Muted,true);
        var title=Box(row,"Name",185,8,-427,112,0,1,1,1);
        Label(title,"",36,Ink);
        var tmp=title.GetComponent<TMP_Text>();
        tmp.enableAutoSizing=true;
        tmp.fontSizeMin=30;
        tmp.fontSizeMax=36;
        Label(Box(row,"Detail",185,119,-217,149,0,1,1,1),"",28,Muted);
        var toggle=Box(row,"Switch",-228,18,200,100,1,1,1,1);
        Action(toggle);
        for(int i=0;i<2;i++) {
            bool on=i==1;
            var state=Box(toggle,on?"On":"Off",0,10,200,80);
            Paint(state,on?Accent:new Color32(168,171,173,255),true);
            Paint(Box(state,"Knob",on?128:8,8,64,64),White,true);
            Label(Box(state,"Label",on?0:72,0,128,80),on?"ON":"OFF",31,White,true);
        }
        row.gameObject.SetActive(false);
    }

    static void SpriteAsset() {
        const int size=84;
        var t=new Texture2D(size,size,TextureFormat.RGBA32,false);
        for(int y=0;y<size;y++) for(int x=0;x<size;x++) {
            var d = new Vector2(Mathf.Max(0,Mathf.Abs(x-41.5f)-2),Mathf.Max(0,Mathf.Abs(y-41.5f)-2));
            t.SetPixel(x,y,new Color(1,1,1,Mathf.Clamp01(40.5f-d.magnitude)));
        }
        File.WriteAllBytes("Assets/Pill.png",t.EncodeToPNG());
        Object.DestroyImmediate(t);
        AssetDatabase.ImportAsset("Assets/Pill.png");
        var importer=(TextureImporter)AssetImporter.GetAtPath("Assets/Pill.png");
        importer.textureType=TextureImporterType.Sprite;
        importer.spriteImportMode=SpriteImportMode.Single;
        importer.spriteBorder=new Vector4(40,40,40,40);
        importer.mipmapEnabled=false;
        importer.textureCompression=TextureImporterCompression.Uncompressed;
        importer.SaveAndReimport();
        pill=AssetDatabase.LoadAssetAtPath<Sprite>("Assets/Pill.png");
        if (!pill) throw new Exception("Missing rounded sprite");
    }

    public static void Build() {
        SpriteAsset();
        var root=Box(null,"GmiManager",0,0,0,0);
        root.gameObject.SetActive(false);
        var canvas=root.gameObject.AddComponent<Canvas>();
        canvas.renderMode=RenderMode.ScreenSpaceOverlay;
        canvas.sortingOrder=31000;
        var scaler=root.gameObject.AddComponent<CanvasScaler>();
        scaler.uiScaleMode=CanvasScaler.ScaleMode.ScaleWithScreenSize;
        scaler.referenceResolution=new Vector2(1080,1560);
        scaler.screenMatchMode=CanvasScaler.ScreenMatchMode.Expand;
        root.gameObject.AddComponent<GraphicRaycaster>();
        pending=Box(root,"Pending",0,0,0,0).gameObject;
        pending.SetActive(false);
        Paint(Fill(root,"Backdrop"),new Color32(245,245,246,255),false,true);
        // Expand gives us at least the reference width and height. Stretch
        // vertically on tall screens, centre the reading column on wide ones.
        var panel=Box(root,"Panel",-540,0,1080,0,.5f,0,.5f,1);
        var header=Box(panel,"Header",38,42,384,98);
        Paint(header,Line,true);
        Paint(Fill(header,"Surface",4),White,true);
        Paint(Box(header,"Accent",29,35,28,28),Accent,true);
        Label(Box(header,"Title",69,0,300,98),"MOD 管理",42,Ink);
        Label(Box(panel,"Count",-633,42,310,98,1,1,1,1),"",30,Muted,true);
        Page(panel,"Body"); Page(panel,"Hair");
        var tabs=Box(panel,"Tabs",45,-194,-90,110,0,0,1,0);
        Paint(tabs,White,true);
        Tab(tabs,"Body","服装",0);
        Tab(tabs,"Hair","发型",.5f);
        Paint(Box(tabs,"Divider",-1,35,2,40,.5f,1,.5f,1),Line);
        var back=Box(panel,"Back",-300,42,250,98,1,1,1,1);
        Action(back);
        Paint(Fill(back,"Surface"),new Color32(163,151,151,255),true);
        Label(Fill(back,"Label"),"‹   返回",36,White,true);
        Row(root);
        const string path="Assets/GmiManager.prefab";
        PrefabUtility.SaveAsPrefabAsset(root.gameObject,path);
        Object.DestroyImmediate(root.gameObject);
        Directory.CreateDirectory("out");
        var manifest=BuildPipeline.BuildAssetBundles("out", new[] {
            new AssetBundleBuild { assetBundleName="gmi_manager.bundle",assetNames=new[]{path} }
        }, BuildAssetBundleOptions.ForceRebuildAssetBundle,BuildTarget.StandaloneWindows64);
        if(!manifest) throw new Exception("UI build failed");
        Verify();
    }

    public static void Verify() {
        var bundle=AssetBundle.LoadFromFile(Path.GetFullPath("out/gmi_manager.bundle"));
        if(!bundle) throw new Exception("bundle load failed");
        var prefab=bundle.LoadAsset<GameObject>("Assets/GmiManager.prefab");
        for(int pass=0;pass<3;pass++) {
            var instance=Object.Instantiate(prefab);
            var root=instance.transform;
            var pending=root.Find("Pending").gameObject;
            var row=root.Find("Row");
            var content=root.Find("Panel/Body/Viewport/Content");
            var first=Object.Instantiate(row,content,false);
            var second=Object.Instantiate(row,content,false);
            ((RectTransform)second).anchoredPosition=new Vector2(0,-278);
            ((RectTransform)content).sizeDelta=new Vector2(0,556);
            root.Find("Panel/Hair").gameObject.SetActive(false);
            // A clean project doesn't need TMP Essentials or any game font to run input tests.
            foreach (var label in instance.GetComponentsInChildren<TMP_Text>(true)) label.enabled=false;
            first.gameObject.SetActive(true);
            second.gameObject.SetActive(true);
            // Editor batch mode doesn't draw overlay canvases. Render one camera
            // pass so GraphicRaycaster can use real, nonnegative graphic depths.
            var camera=new GameObject("ManagerInputTest").AddComponent<Camera>();
            camera.orthographic=true;
            var canvas=root.GetComponent<Canvas>();
            canvas.renderMode=RenderMode.ScreenSpaceCamera;
            canvas.worldCamera=camera;
            instance.SetActive(true);
            Canvas.ForceUpdateCanvases();
            camera.Render();
            foreach(var control in new[]{first.Find("Switch"),root.Find("Panel/Tabs/Hair"),
                root.Find("Panel/Tabs/Body"),root.Find("Panel/Back")}) {
                var signal=control.Find("Signal").gameObject;
                var rect=(RectTransform)control;
                var pointer=new PointerEventData(null) {
                    position=RectTransformUtility.WorldToScreenPoint(camera,rect.TransformPoint(rect.rect.center))
                };
                var hits=new System.Collections.Generic.List<RaycastResult>();
                instance.GetComponent<GraphicRaycaster>().Raycast(pointer,hits);
                if(hits.Count==0 || hits[0].gameObject!=control.gameObject)
                    throw new Exception("Blocked input: "+control.name+" "+pointer.position+" hits="+hits.Count+
                        " depth="+rect.GetComponent<Image>().depth+" screen="+Screen.width+"x"+Screen.height+
                        " clipped="+rect.GetComponent<CanvasRenderer>().cull+" registered="+
                        GraphicRegistry.GetRaycastableGraphicsForCanvas(root.GetComponent<Canvas>()).Count);
                var click=control.GetComponent<Button>().onClick;
                if(click.GetPersistentEventCount()!=2 || click.GetPersistentTarget(0)!=signal ||
                   click.GetPersistentTarget(1)!=pending) throw new Exception("Wrong event targets");
                for(int i=0;i<2;i++)
                    click.SetPersistentListenerState(i,UnityEngine.Events.UnityEventCallState.EditorAndRuntime);
                control.GetComponent<Button>().OnPointerClick(new UnityEngine.EventSystems.PointerEventData(null) {
                    button=UnityEngine.EventSystems.PointerEventData.InputButton.Left
                });
                if(!pending.activeSelf || !signal.activeSelf || second.Find("Switch/Signal").gameObject.activeSelf)
                    throw new Exception("Signal isolation failure: "+control.name);
                signal.SetActive(false);
                pending.SetActive(false);
                control.GetComponent<Button>().OnPointerClick(new UnityEngine.EventSystems.PointerEventData(null) {
                    button=UnityEngine.EventSystems.PointerEventData.InputButton.Right
                });
                if(pending.activeSelf || signal.activeSelf) throw new Exception("Right-click registered");
            }
            var scroll=root.Find("Panel/Body").GetComponent<ScrollRect>();
            if(scroll.content!=content || !scroll.vertical || scroll.horizontal ||
               !scroll.viewport.GetComponent<RectMask2D>()) throw new Exception("Scroll setup");
            ((RectTransform)content).sizeDelta=new Vector2(0,278*50);
            Canvas.ForceUpdateCanvases();
            scroll.verticalNormalizedPosition=0;
            if(((RectTransform)content).anchoredPosition.y<=0) throw new Exception("Long list did not scroll");
            scroll.verticalNormalizedPosition=1;
            if(Math.Abs(((RectTransform)content).anchoredPosition.y)>1) throw new Exception("List reset failed");
            var empty=Object.Instantiate(row,root.Find("Panel/Hair/Viewport/Content"),false);
            foreach (var label in empty.GetComponentsInChildren<TMP_Text>(true)) label.enabled=false;
            empty.Find("Switch").gameObject.SetActive(false);
            empty.gameObject.SetActive(true);
            root.Find("Panel/Body").gameObject.SetActive(false);
            root.Find("Panel/Hair").gameObject.SetActive(true);
            if(!empty.gameObject.activeInHierarchy || empty.GetComponentInChildren<Button>() ||
                first.gameObject.activeInHierarchy) throw new Exception("Empty list state");
            if(root.Find("Panel/Tabs").GetComponentsInChildren<Button>(true).Length!=2 ||
                root.GetComponentsInChildren<ScrollRect>(true).Length!=2 ||
                !root.Find("Panel/Back/Surface").GetComponent<Image>().sprite)
                throw new Exception("Invalid manager controls");
            Object.DestroyImmediate(instance);
            Object.DestroyImmediate(camera.gameObject);
        }
        bundle.Unload(true);
        Debug.Log("RC5 manager bundle checks passed");
    }
}
