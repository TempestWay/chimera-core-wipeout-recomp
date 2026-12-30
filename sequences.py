"""Use register tables from the same shadPS4 revision as the port."""
from pathlib import Path
import re
root = Path('upstream/gpu/shadps4/core/libraries/gnmdriver')
with Path('build/sequences.h').open('w') as output:
    for name in ['InitSequence350','CtxInitSequence400','ClearStateSequence']:
        source = 'gnmdriver.cpp' if name=='ClearStateSequence' else 'gnmdriver_init.h'
        data = (root/source).read_text().split('std::array '+name+'{',1)[1].split('};',1)[0]
        values = re.sub(r'//[^\n]*','',data)
        assert re.fullmatch(r'[\s0-9a-fA-Fxu,]+',values)
        output.write('static const uint32_t '+name+'[]={'+values+'};\n')
    driver = (root/'gnmdriver.cpp').read_text()
    for name, count in [('shader_code',32), ('ps0_code',32), ('ps1_code',27)]:
        data = driver.split('std::array '+name+' alignas(256) = {',1)[1].split('};',1)[0]
        values = re.sub(r'//[^\n]*','',data)
        assert re.fullmatch(r'[\s0-9a-fA-FxuU,]+',values)
        assert len([v for v in values.split(',') if v.strip()]) == count
        output.write('_Alignas(256) static const uint32_t '+name+'[]={'+values+'};\n')
