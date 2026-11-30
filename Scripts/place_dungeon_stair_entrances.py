"""Place the forward passages on the authored dungeons' upper landings."""

import unreal as u

editor = u.EditorLevelLibrary
purple = u.load_asset('/Game/AshenRift/Materials/M_Rune')
assert purple

# Upper landings with a continuous walkable floor in front of the stairs.
landings = (
    ('Map_Dungeon1', (1110, -40, 12), 2, '前往地牢二'),
    ('Map_Dungeon2', (-1320, 505, 12), 3, '前往地牢三'),
    ('Map_Dungeon3', (-5980, 1000, 12), 0, '前往守望者区域'),
)

for map_name, position, next_dungeon, prompt in landings:
    assert editor.load_level('/Game/AshenRift/Maps/' + map_name), map_name
    prefix = editor.get_editor_world().get_path_name() + ':'
    actors = [actor for actor in editor.get_all_level_actors()
              if actor.get_path_name().startswith(prefix)]
    by_label = {actor.get_actor_label(): actor for actor in actors}
    passage = by_label.get('DungeonStairEntrance')
    if not passage:
        passage = u.ARDungeonEditorLibrary.create_expedition_passage(editor.get_editor_world(), u.Vector(*position))
        assert passage, map_name
        passage.set_actor_label('DungeonStairEntrance')
    passage.set_actor_location(u.Vector(*position), False, True)
    passage.tags = ['DungeonStairEntrance']
    passage.set_editor_property('next_dungeon', next_dungeon)
    passage.set_editor_property('prompt', u.Text(prompt))
    passage.mesh.set_material(0, purple)

    if map_name == 'Map_Dungeon3':
        # The boss arena is already streamed into this expedition.
        boss_entrance = by_label['ExpeditionBossEntrance']
        destination = boss_entrance.get_editor_property('destination')
        assert destination
        passage.set_editor_property('destination', destination)
    if map_name == 'Map_Dungeon1' and 'DungeonExit_ToDungeon2' in by_label:
        assert editor.destroy_actor(by_label['DungeonExit_ToDungeon2'])

    # Let runtime Recast rebuild after the original blocker has been removed.
    for actor in actors:
        if isinstance(actor, u.RecastNavMesh):
            assert editor.destroy_actor(actor), map_name
    assert editor.save_current_level(), map_name
    u.log('AR_STAIR_ENTRANCE {} {}'.format(map_name, position))
