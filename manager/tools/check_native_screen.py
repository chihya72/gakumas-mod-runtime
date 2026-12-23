"""Read-only DMM prefab and metadata check. Requires UnityPy and the installed game data directory."""
from pathlib import Path
import sys
import UnityPy
from metadata_index import load


def child(root, path):
    for name in path.split('/'):
        candidates = [p.read() for p in root.m_Children]
        root = next((t for t in candidates if t.m_GameObject.read().m_Name == name), None)
        if root is None:
            raise ValueError(f'Missing {name} in {path}')
    return root


def require(tr, *scripts):
    types = set()
    for pair in tr.m_GameObject.read().m_Component:
        if pair.component.get_obj().type.name == 'MonoBehaviour':
            mb = pair.component.read()
            if mb.m_Script.path_id:
                types.add(mb.m_Script.read().m_ClassName)
    missing = set(scripts) - types
    if missing:
        raise ValueError(f'{tr.m_GameObject.read().m_Name} missing {missing}')


def check(data):
    classes = {t: (methods, fields) for t, methods, fields in
               load(str(data / 'il2cpp_data' / 'Metadata' / 'global-metadata.dat'))}
    for t, fields in {
        'Qua.UI.StaticTabBase`3': ['_prepareTabs'],
        'Qua.UI.Internal.TabPageButtonPair': ['page', 'button'],
        'Campus.Common.UI.CampusTabButtonGroupBase`2': ['_firstTabButton', '_lastTabButton', '_middleTabButtons'],
        'Campus.Common.UI.CampusSimpleTab': ['_tabController'],
        'Campus.Common.SwitchButton': ['_button', '_toOnPlayer', '_toOffPlayer'],
    }.items():
        if not set(fields).issubset(classes[t][1]):
            raise ValueError(f'Unexpected fields in {t}')
    for typ, names in {
        'Campus.Common.UI.CampusSimpleTab': ['InitializeAsync(ct)', 'OpenByIndexAsync(index, ct)'],
        'Campus.Common.UI.CampusSimpleTabController': ['Dispose()'],
        'Campus.OutGame.OutGameScenePresenter': ['get_FooterPresenter()'],
        'Campus.OutGame.Home3DManager': ['get_SceneLayout()', 'get_IsWaitTransitionMotion()',
            'IsActorAlive(situationType)', 'DestroyActor(situationType)', 'TryLoadActorAsync(situationType, ct)',
            'ResetCurrentSituationType()', 'TryCancelTapReactionCancellationToken()', 'UpdateCharactersAsync(ct)'],
        'Campus.Common.CampusHomeSceneLayout': ['get_CurrentType()'],
        'Campus.OutGame.Costume.CostumeSelect3DController': ['get_CurrentActorBodyCostumeId()',
            'get_CurrentActorHeadCostumeId()', 'get_IsChangeCostume()', 'CreateActorAsync(costume, head, isPlayIdleMotion, ct)'],
        'Qua.UI.WindowPresenterBase': ['get_TopNode()', 'get_TopScreen()'],
        'Campus.OutGame.HomeWindowPresenter': [],
        'Campus.OutGame.CostumeWindowPresenter': [],
        'Cysharp.Threading.Tasks.UniTask': ['GetAwaiter()'],
        'System.Threading.CancellationTokenSource': ['get_Token()', 'Cancel()', 'Dispose()'],
        'Campus.Common.Extensions.CanvasGroupExtensions': ['static DOFadeBlocking(canvasGroup, alpha, duration)'],
        'Campus.OutGame.OutGameFooterView': ['get_BackButton()', 'get_HomeButton()'],
        'Campus.Common.MenuView': ['get_CloseButton()'],
        'Qua.UI.ButtonBase': ['OnClickedHandler()'],
    }.items():
        for name in names:
            if name not in classes.get(typ, ([], []))[0]:
                raise ValueError(f'Missing {typ}.{name}')
    env = UnityPy.load(str(data / 'data.unity3d'))
    resources = next(o for o in env.objects if o.type.name == 'ResourceManager')
    entry = dict(resources.read_typetree()['m_Container'])['prefabs/screen/settingtopscreen']
    # ResourceManager lives in globalgamemanagers. Its PPtr is external.
    source = next(o for o in env.objects if o.assets_file.name == 'resources.assets'
                  and o.path_id == entry['m_PathID'] and o.type.name == 'GameObject').read()
    root = source.m_Component[0].component.read()
    require(root, 'SettingTopScreenView')
    canvas = child(root, 'ScreenCanvas')
    require(canvas, 'CampusCanvas', 'CampusGraphicRaycaster')
    require(child(canvas, 'ContentArea/OverlayTitle'), 'OverlayTitleView')
    require(child(canvas, 'ContentArea/OverlayTitle/Background'), 'Image', 'CampusGlass', 'BackgroundBlur')
    tab = child(canvas, 'ContentArea/CampusSimpleTab')
    require(tab, 'CampusSimpleTab')
    group = child(tab, 'CampusSimpleTabButtonGroup')
    require(group, 'CampusSimpleTabButtonGroup')
    pages = child(tab, 'TabPageGroup')
    require(pages, 'DragFlickGesture')
    scroll = child(pages, 'Preference/CampusVerticalScrollView')
    require(scroll, 'CampusScrollRect')
    row = child(scroll, 'Viewport/Content/FPS/StandaloneVsync')
    require(child(row,'Daily'),'CampusText')
    require(child(row,'Description'),'CampusText')
    switch = child(row,'VSyncSwitch')
    require(switch,'CampusButton','SwitchButton')
    child(switch,'Timeline')
    print('Native template OK. Source pages:',[p.read().m_GameObject.read().m_Name for p in pages.m_Children])
    found = 0
    for o in env.objects:
        if o.type.name != 'GameObject':
            continue
        obj = o.read()
        if obj.m_Name != 'OutGameFooter':
            continue
        tr = obj.m_Component[0].component.read()
        require(tr, 'OutGameFooterView', 'OutGameFooterPresenter')
        area = child(tr, 'Canvas/ContentArea')
        layout = child(area,'FooterRoot/FooterTransitionRoot/HorizontalLayout')
        for path in ('HomeButtonRoot/Separator/Image', 'HelpButtonRoot/Separator/Image'):
            require(child(layout, path), 'Image')
        for path in ('FooterRoot/FooterTransitionRoot/Glass', 'MenuButtonRoot/MenuButton/ButtonRoot/Glass'):
            require(child(area, path), 'Image', 'CampusGlass', 'BackgroundBlur')
        for name in ('HomeButtonRoot/HomeButton','HelpButtonRoot/HelpButton','BackButton'):
            require(child(layout,name),'CampusButton')
        require(child(area,'MenuButtonRoot/MenuButton'),'GlassButton')
        found += 1
    if not found:
        raise ValueError('Missing footer')
    print('Footer layouts OK:',found)


if __name__ == '__main__':
    check(Path(sys.argv[1]))
