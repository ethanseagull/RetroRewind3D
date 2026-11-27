"""Canonical local map catalog; IDs and archive names come from pinned Kinoko.

The 42 retail courses come first (id = Kinoko course id). Retro Rewind tracks
imported by tools/retro_rewind.py follow with ids 42 and up: 'id' keys their
cooked data, 'enum' is the stock slot whose course id the race runs with
(as on the Wii, where a Pulsar track replaces its slot's archive). Its battle
arenas (ConfigBT.pul) come last, kind 'arena', each in a retail battle slot."""
import json,re
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
CUPS=[('Mushroom',[8,1,2,4]),('Flower',[0,5,6,7]),('Star',[9,15,11,3]),('Special',[14,10,12,13]),('Shell',[16,20,25,26]),('Banana',[27,31,23,18]),('Leaf',[21,30,29,17]),('Lightning',[24,22,19,28]),('Arena',[33,32,35,34,36,39,40,41,37,38])]
DISPLAY={4:"Toad's Factory",7:"Wario's Gold Mine",12:"Bowser's Castle",28:"N64 Bowser's Castle",29:"N64 DK's Jungle Parkway",34:'Chain Chomp Wheel'}
RETAIL=42
RR_CATALOG=ROOT/'data/retro-rewind/catalog.json'
def retro_rewind(arenas=False):
    """The imported Retro Rewind race tracks (tools/retro_rewind.py), or [];
    with arenas, the tracks and then its battle arenas."""
    if not RR_CATALOG.is_file():return []
    data=json.loads(RR_CATALOG.read_text(encoding='utf-8'))
    return data['tracks']+(data.get('arenas',[]) if arenas else [])
def courses(retail_only=False):
    text=(ROOT/'vendor/kinoko/include/Common.hh').read_text()
    enums={int(n):name for name,n in re.findall(r'(\w+)\s*=\s*(\d+)',text.split('enum class Course {')[1].split('};')[0])}
    names=re.findall(r'"([^"]+)"|\b(nullptr)\b',text.split('COURSE_NAMES[59] = {')[1].split('};')[0])
    result=[]
    for cup,ids in CUPS:
        for slot,i in enumerate(ids):
            archive=names[i][0];assert archive
            result.append({'id':i,'enum':enums[i],'name':DISPLAY.get(i,enums[i].replace('_',' ')), 'kind':'race' if i<32 else 'arena','cup':cup,'slot':slot,'archive':f'Race/Course/{archive}.szs','key':archive,'prefix':f'course_{i:02d}','stock':i})
    assert len(result)==RETAIL and len({c['id'] for c in result})==RETAIL
    if retail_only:return result
    for n,t in enumerate(retro_rewind(arenas=True)):
        i=RETAIL+n;stock=t['slot'];arena=t['set']=='BT'
        assert (32<=stock<42) if arena else stock<32,('Retro Rewind track in the wrong kind of slot',t['file'])
        # Variants follow every main track; they keep their main track's cup
        # and slot ('parent': its position among the Retro Rewind tracks).
        result.append({'id':i,'enum':enums[stock],'name':t['name'],'kind':'arena' if arena else 'race','cup':t['cup_name'],'slot':t['cup_slot'],'parent':t['parent'],
                       'archive':t['archive'],'key':'rr_'+t['file'],'prefix':f'course_{i:02d}','stock':stock,'music':t['music'],
                       'retro_rewind':{'set':t['set'],'index':t['index'],'variant':t['variant'],'file':t['file'],'crc32':t['crc32'],
                                       'music_names':t['music_names'],'music_files':[m['file'] for m in t['music_files']]}})
    return result
if __name__=='__main__':print(json.dumps({'version':1,'courses':courses()},indent=2))
