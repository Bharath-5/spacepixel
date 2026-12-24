"""Generate tables of every Vulkan feature bit and device extension from vk.xml."""
import re, sys
import xml.etree.ElementTree as ET
root = ET.parse(sys.argv[1]).getroot()
isvk = lambda e: 'vulkan' in e.get('supported', 'vulkan').split(',')
structs = {t.get('name'): t for t in root.iter('type') if t.get('category') == 'struct' and not t.get('alias')}
owner, exts = {}, []
for x in root.find('extensions'):
    if x.tag != 'extension' or not isvk(x): continue
    if x.get('type') == 'device': exts.append((x.get('name'), x.get('promotedto') or ''))
    if x.get('platform') or x.get('provisional') == 'true': continue
    for r in x.iter('require'):
        for t in r.iter('type'): owner.setdefault(t.get('name'), x.get('name'))
def bits(t): return [m.find('name').text for m in t.iter('member') if m.find('type').text == 'VkBool32' and m.get('api', 'vulkan') == 'vulkan']
with open(sys.argv[2], 'w') as o:
    o.write('static const std::vector<FeatureStruct> kFeatureStructs={\n')
    core = ','.join('{"%s",offsetof(VkPhysicalDeviceFeatures2,features)+offsetof(VkPhysicalDeviceFeatures,%s)}' % (b, b) for b in bits(structs['VkPhysicalDeviceFeatures']))
    o.write('{"VkPhysicalDeviceFeatures2",VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,sizeof(VkPhysicalDeviceFeatures2),"",0,{%s}},\n' % core)
    for n, t in structs.items():
        if 'VkPhysicalDeviceFeatures2' not in (t.get('structextends') or ''): continue
        m = re.fullmatch(r'VkPhysicalDeviceVulkan1(\d)Features', n)
        if not m and n not in owner: continue
        if not m and not re.search(r'[A-Z]{2,}$', n): continue   # promoted: members live in Vulkan1xFeatures
        st = next(x.get('values') for x in t.iter('member') if x.find('name').text == 'sType')
        o.write('{"%s",%s,sizeof(%s),"%s",%s,{%s}},\n' % (n, st, n, '' if m else owner[n], m.group(1) if m else 0,
            ','.join('{"%s",offsetof(%s,%s)}' % (b, n, b) for b in bits(t))))
    o.write('};\nstatic const std::vector<std::pair<const char*,const char*>> kDeviceExts={\n')
    for e in exts: o.write('{"%s","%s"},\n' % e)
    o.write('};\n')
