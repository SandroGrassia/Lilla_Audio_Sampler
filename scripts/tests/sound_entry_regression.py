"""Repository availability must be initialized before the first Sound page draw."""
from pathlib import Path
import re

source = (Path(__file__).resolve().parents[2] / 'src/main.cpp').read_text(encoding='utf-8')
entries = 0
for match in re.finditer(r'Lilla_state = SOUND_EDIT;', source):
    end = source.index('Display_Sound.Show_SOUND_page(', match.end())
    entry = source[match.start():end]
    # Direct Sampling uses its recording, independently of repository browsing.
    if 'Sound_id = SOUNDS_MAX + channel;' in source[max(0, match.start()-200):end]:
        continue
    assert 'S_flash_first = Get_next_raw_file_in_flash(-1);' in entry, 'Flash availability is stale at entry'
    assert 'S_sd_files = (S_flash_first < 0 || SdSoundSource::Is_sd(Sound[Sound_id].file)) ? SdSoundSource::Catalog_count() : 0;' in entry, 'Opening a Flash Sound should skip SD initialization'
    entries += 1
assert entries == 4, entries
entry_start = source.index('if (entering_sound_edit && Lilla_state_0 != DIRECT_SAMPLING)')
entry_end = source.index('const bool no_browser_audio', entry_start)
assert 'browse_flash();' not in source[entry_start:entry_end]
assert 'browse_sd(0);' not in source[entry_start:entry_end]
print('PASS: all four patch/MIDI-loop Sound entry paths refresh repositories before rendering')

browse = source[source.index('case value_S_BrowseSd:'):]
assert browse.index('S_sd_files = SdSoundSource::Catalog_count();') < browse.index('browse_sd(0);')
