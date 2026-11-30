"""Preserve the existing navigation volumes in Windows cooked maps."""

import unreal

editor = unreal.EditorLevelLibrary
volumes_by_map = {
    'Map_Dungeon3': {
        'DungeonThreeNavigation', 'ShopNavigation', 'BossNavigation', 'BranchWingNavigation',
    },
    'Map_RandomRuins': {'RandomRuinsNavigation'},
}

for name, expected in volumes_by_map.items():
    assert editor.load_level('/Game/AshenRift/Maps/' + name), name
    volumes = {
        actor.get_actor_label(): actor for actor in editor.get_all_level_actors()
        if isinstance(actor, unreal.NavMeshBoundsVolume)
    }
    assert set(volumes) == expected, (name, list(volumes))
    for label, volume in volumes.items():
        center, extent = volume.get_actor_bounds(False)
        assert min(extent.x, extent.y, extent.z) > 0, label
        assert unreal.ARDungeonEditorLibrary.resize_navigation_bounds(volume, center, extent), label
    assert editor.save_current_level(), name
    unreal.log('Saved cooked navigation volumes for ' + name)
