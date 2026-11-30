"""Park upright door leaves beside their arches and fit solid collision.

For commandlet use, pass "-ini:Engine:[/Script/NavigationSystem.NavigationSystemV1]:CrowdManagerClass=None"
during asset editing so removing stale Recast actors does not recreate the editor crowd manager.
Set ASHEN_DOOR_REPAIR_MAP to one map name to repair only that map.
"""

import os

import unreal as u

editor = u.EditorLevelLibrary

placements = {
    'Map_Dungeon1': {
        'SM_wall_doorway_scaffold_door': ((-185, 195, 0), 90),
    },
    'Map_Dungeon2': {
        'SM_wall_doorway_scaffold_door': ((-180, -943, 0), 0),
        'SM_wall_doorway_door': ((1190, -344, 0), 0),
    },
    'Map_Dungeon3': {
        'SM_wall_doorway_scaffold_door2': ((-661, 240, 0), 90),
        'SM_wall_doorway_scaffold_door': ((1990, -240, 0), 90),
        'SM_wall_doorway_door': ((375, -1729, 0), 0),
        'SM_wall_doorway_door2': ((375, 1760, 0), 0),
        'SM_wall_doorway_door3': ((-680, -2368, 0), 0),
        'SM_wall_doorway_scaffold_door4': ((-3520, 1322, 0), 0),
    },
}

target_map = os.environ.get('ASHEN_DOOR_REPAIR_MAP')
for map_name in [target_map] if target_map else placements:
    doors = placements[map_name]
    assert editor.load_level('/Game/AshenRift/Maps/' + map_name)
    actors = {a.get_actor_label(): a for a in editor.get_all_level_actors()}
    for label, (location, yaw) in doors.items():
        leaf = actors[label]
        mesh = leaf.static_mesh_component.static_mesh
        assert mesh.get_name() in ('SM_wall_doorway_door', 'SM_wall_doorway_scaffold_door'), label
        rotation = u.Rotator(yaw=yaw, roll=90)
        leaf.set_actor_location_and_rotation(u.Vector(*location), rotation, False, True)
        collider_label = 'OpenLeafCollision_' + label
        collider = u.ARDungeonEditorLibrary.fit_door_leaf_collision(leaf, actors.get(collider_label))
        assert collider, label
        collider.set_actor_label(collider_label)
        u.log('Parked door and fitted blocker: ' + map_name + '/' + label)
    # Navigation is generated at runtime from the saved bounds.
    level_prefix = editor.get_editor_world().get_path_name() + ':'
    for actor in editor.get_all_level_actors():
        if isinstance(actor, u.RecastNavMesh) and actor.get_path_name().startswith(level_prefix):
            assert editor.destroy_actor(actor), map_name
    assert editor.save_current_level()
