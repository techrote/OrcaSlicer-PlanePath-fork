#!/usr/bin/env python3
"""Qualify old explicit-script project metadata recovery against native sliced outputs.
Only for the isolated single-tool QA washer fixture. No manufacturing claim.
"""
import argparse,json,pathlib
from compare_role_seed import ROLES,motion,pick,project,req,sha

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('qa_root',type=pathlib.Path)
    p.add_argument('historical_reset_gcode',type=pathlib.Path)
    p.add_argument('historical_custom_gcode',type=pathlib.Path)
    a=p.parse_args();r=a.qa_root
    source={n:project(r/'inputs'/(n+'.3mf')) for n in ('legacy','custom','stock','bad-pin')}
    names=('legacy-reopen','legacy-second-reopen','legacy-diagnostic','custom-reopen','stock-reopen')
    output={n:project(r/n/(n+'.3mf')) for n in names}
    settings={n:pick(source[n][0]) for n in ('legacy','custom')}
    req(source['legacy'][0]['different_settings_to_system']==['','',''],'input not the malformed blank metadata case')
    req(source['legacy'][0]['sparse_infill_density']=='100%' and source['legacy'][0]['detect_narrow_internal_solid_infill']=='0','legacy input settings unexpectedly changed')
    req(source['custom'][0]['print_settings_id']!=source['legacy'][0]['print_settings_id'],'custom process not independent')
    req(settings['legacy']==settings['custom'],'input script role bindings diverge')
    expected_bad=dict(source['legacy'][0]);key='top_surface_script_pattern';old=expected_bad[key]
    expected_bad[key]=old[:-1]+('0' if old[-1]!='0' else '1')
    req(source['bad-pin'][0]==expected_bad,'invalid pin fixture differs by another option')
    geo={n:entry[1] for n,entry in source.items()};geo.update({n:entry[1] for n,entry in output.items()})
    req(len(set(geo.values()))==1,'mesh or placement changed')
    for n in names[:3]:
        c=output[n][0];req(pick(c)==settings['legacy'],'explicit legacy bindings lost')
        req((c['sparse_infill_density'],c['detect_narrow_internal_solid_infill'])==('15%','1'),'ordinary stock refresh not observed')
    c=output['custom-reopen'][0];req(pick(c)==settings['custom'],'legitimate custom bindings lost')
    req((c['sparse_infill_density'],c['detect_narrow_internal_solid_infill'])==('100%','0'),'legitimate custom process options lost')
    stock=output['stock-reopen'][0]
    for prefix in ('top_surface','bottom_surface','internal_solid_infill'):
        for suffix in ('_pattern','_script_pattern','_script_params'):
            key=prefix+suffix;req(stock[key]==source['stock'][0][key],'ordinary stock role changed')
        req(not stock[prefix+'_script_pattern'] and stock[prefix+'_pattern']!='scriptedplanepath','stock gained scripted role')
    stat={};raw={}
    for n in names:
        stat[n],raw[n]=motion((r/n/'plate_1.gcode').read_text(encoding='utf-8'))
    stat['historical-reset'],raw['historical-reset']=motion(a.historical_reset_gcode.read_text(encoding='utf-8'))
    stat['historical-custom'],raw['historical-custom']=motion(a.historical_custom_gcode.read_text(encoding='utf-8'))
    for role in ROLES:
        req(raw['legacy-reopen'][role]==raw['legacy-second-reopen'][role]==raw['legacy-diagnostic'][role],role+' changed on valid repeat/reopen')
        req(stat['legacy-reopen'][role]['role_motion_sha256']==stat['legacy-second-reopen'][role]['role_motion_sha256'],role+' literal command changed')
        req(raw['legacy-reopen'][role]!=raw['stock-reopen'][role],role+' silently reverted to stock path')
        req(raw['stock-reopen'][role]==raw['historical-reset'][role],role+' historical reset control does not match current stock')
        req(raw['custom-reopen'][role]==raw['historical-custom'][role],role+' legitimate custom differs from retained reference')
    for role in ('Top surface','Bottom surface'):
        req(raw['legacy-reopen'][role]==raw['custom-reopen'][role],role+' legacy restored script differs from legitimate custom')
    req(raw['legacy-reopen']['Internal solid infill']!=raw['custom-reopen']['Internal solid infill'],'expected ordinary stock refresh to change internal geometry')
    receipt=json.loads((r/'qa-receipt.json').read_text())
    req(all(receipt[n]['exit']==0 for n in names if n!='legacy-diagnostic'),'valid cases did not exit 0')
    req(receipt['bad-pin']['exit']!=0 and not receipt['bad-pin']['files'],'invalid pin accepted or produced output')
    req('Scripted PlanePath package is unresolved or changed' in (r/'bad-pin'/'stderr.txt').read_text(),'invalid pin lacks diagnostic')
    req('retained an explicit scripted project binding missing from preset override metadata' in (r/'legacy-diagnostic'/'native.log').read_text(errors='replace'),'successful legacy project lacks warning')
    print(json.dumps({'status':'PASS','mesh_transform_sha256':next(iter(geo.values())),'matched_role_motion_stats':stat,'ordinary_settings_refreshed_only_on_legacy':True,'invalid_pin_exit':receipt['bad-pin']['exit'],'bad_pin_no_output':True,'actual_legacy_warning':True},indent=2,sort_keys=True))
if __name__=='__main__':main()
