"""Build the MO2 installer and compare every selection to the manual files."""
from itertools import product
from xml.etree import ElementTree as ET


def xml(root):
    ET.indent(root, space='  ')
    return ET.tostring(root, encoding='utf-8', xml_declaration=True)


def installer(base, translations, tables, banner):
    add = ET.SubElement
    meta = ET.Element('fomod')
    for key, val in [('Name', 'MojaveSense'), ('Author', 'SrlDnk'), ('Version', '1.0.0'),
                     ('Website', 'https://github.com/SrlDnk/MojaveSense')]:
        add(meta, key).text = val
    payload = {'fomod/info.xml': xml(meta), 'fomod/vegas.gif': banner}
    doc = ET.Element('config', {'xmlns:xsi': 'http://www.w3.org/2001/XMLSchema-instance',
                                'xsi:noNamespaceSchemaLocation': 'http://qconsulting.ca/fo3/ModConfig5.0.xsd'})
    add(doc, 'moduleName').text = 'MojaveSense 1.0'
    add(doc, 'moduleImage', path='fomod\\vegas.gif', showImage='true')
    required = add(doc, 'requiredInstallFiles')
    steps = add(doc, 'installSteps', order='Explicit')
    step = add(steps, 'installStep', name='Installation / Установка')
    groups = add(step, 'optionalFileGroups', order='Explicit')

    def group(title):
        g = add(groups, 'group', name=title, type='SelectExactlyOne')
        return add(g, 'plugins', order='Explicit')

    def option(g, name, desc, files, default=False):
        item = add(g, 'plugin', name=name)
        add(item, 'description').text = desc
        if files:
            links = add(item, 'files')
            for src, dst in files:
                add(links, 'file', source=src.replace('/', '\\'), destination=dst.replace('/', '\\'))
        else:
            flag = 'ManualRoot' if default else 'KeepIcons'
            add(add(item, 'conditionFlags'), 'flag', name=flag).text = 'On'
        add(add(item, 'typeDescriptor'), 'type', name='Recommended' if default else 'Optional')

    lang = 'MCM/Translations/MojaveSense.ini'
    idx = 'textures/interface/InterfaceShared.tai'
    common, icons, root = {}, {}, {}
    for key, data in base.items():
        if not key.startswith('Data/'):
            root['Root/' + key] = data
            continue
        dest = key[5:]
        if dest in (lang, idx):
            continue
        if dest.startswith('textures/') and '/MCMExtender/' not in dest:
            icons[dest] = data
        else:
            common[dest] = data
    for folder, files in [('Core', common), ('Buttons', icons)]:
        payload.update({folder + '/' + k: v for k, v in files.items()})
    payload.update(root)
    add(required, 'folder', source='Core', destination='')
    g = group('MCM / Язык меню')
    for code, name, desc in [('EN', 'English', 'English settings menu.'), ('RU', 'Русский', 'Меню настроек на русском языке.')]:
        src = 'Languages/' + code + '.ini'
        payload[src] = translations[code]
        option(g, name, desc, [(src, lang)], code == 'EN')
    g = group('PlayStation prompts / Значки кнопок')
    names = {'Vanilla': ('Vanilla', 'Original game HUD. / Стандартный интерфейс.'),
             'VUIPlus': ('Vanilla UI Plus', 'Requires Vanilla UI Plus. / Нужен установленный Vanilla UI Plus.'),
             'CleanHUD': ('Clean Vanilla HUD', 'Also for Clean Vanilla HUD over Vanilla UI Plus. / В том числе поверх Vanilla UI Plus.')}
    for mode, data in tables.items():
        src = 'Layouts/' + mode + '.tai'
        payload[src] = data
        option(g, *names[mode], [(src, idx)] + [('Buttons/' + k, k) for k in icons], mode == 'Vanilla')
    option(g, 'Keep current icons / Оставить свои', 'No interface overrides. / Для других интерфейсов.', [])
    g = group('Game folder / Корневая папка игры')
    option(g, 'Manual / Вручную',
           'Copy both files from Root in this ZIP next to FalloutNV.exe. / Оба файла из Root в архиве нужно положить рядом с FalloutNV.exe.', [], True)
    option(g, 'MO2 + Root Builder', 'Requires Root Builder in Copy mode. / Требуется Root Builder в режиме Copy.',
           [(k, k) for k in root])
    payload['fomod/ModuleConfig.xml'] = xml(doc)
    tree = ET.fromstring(payload['fomod/ModuleConfig.xml'])
    folders = tree.findall('requiredInstallFiles/folder')
    assert len(folders) == 1 and folders[0].get('destination') == ''
    fixed = folders[0].get('source') + '/'
    choices = [node.findall('plugins/plugin') for node in tree.findall('.//group')]
    count = 0
    for lang_opt, ui_opt, root_opt in product(*choices):
        result = {k[len(fixed):]: v for k, v in payload.items() if k.startswith(fixed)}
        for choice in (lang_opt, ui_opt, root_opt):
            for f in choice.findall('files/file'):
                dest = f.get('destination').replace('\\', '/')
                assert dest not in result and '..' not in dest and not dest.startswith('/')
                result[dest] = payload[f.get('source').replace('\\', '/')]
        expected = dict(common)
        expected[lang] = translations[['EN', 'RU'][choices[0].index(lang_opt)]]
        variant = choices[1].index(ui_opt)
        if variant < len(tables):
            expected.update(icons)
            expected[idx] = list(tables.values())[variant]
        if choices[2].index(root_opt):
            expected.update(root)
        if expected != result:
            raise ValueError('Installer output mismatch')
        count += 1
    print('Verified installer combinations:', count)
    return payload
