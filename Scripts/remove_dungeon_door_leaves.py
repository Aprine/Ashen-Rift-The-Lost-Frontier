"""Remove decorative wooden leaves and their fitted blockers from project maps.

Pass -ini:Engine:[/Script/NavigationSystem.NavigationSystemV1]:CrowdManagerClass=None
when running as a commandlet so runtime navigation can be rebuilt cleanly.
"""

import os

import unreal as u

EDITOR = u.EditorLevelLibrary
LEAF_NAMES = ('wall_doorway_door', 'wall_doorway_scaffold_door')
BLOCKER_TAG = 'OpenDungeonDoorCollision'
OPEN_FRAMES = {
    'SM_wall_doorway': '/Game/Environments/KayKitDungeon/Meshes/Walls/SM_wall_open_scaffold',
    'SM_wall_doorway_scaffold': '/Game/Environments/KayKitDungeon/Meshes/Walls/SM_wall_open_scaffold',
    'wall_doorway': '/Game/AshenRift/KayKit/Architecture/Walls/wall_doorway_sides',
    'wall_doorway_scaffold': '/Game/AshenRift/KayKit/Architecture/Walls/wall_doorway_sides',
}


def is_wooden_leaf(mesh):
    return mesh and is_wooden_leaf_name(mesh.get_name())


def is_wooden_leaf_name(name):
    name = name.lower()
    return (name[3:] if name.startswith('sm_') else name) in LEAF_NAMES


def remove_door_leaves(actors):
    removed = 0
    for actor in actors:
        leaves = [component for component in actor.get_components_by_class(u.StaticMeshComponent)
                  if is_wooden_leaf(component.static_mesh)]
        if BLOCKER_TAG in [str(tag) for tag in actor.tags] or (leaves and isinstance(actor, u.StaticMeshActor)):
            assert EDITOR.destroy_actor(actor), actor
            removed += 1
        else:
            for component in leaves:
                actor.modify()
                component.modify()
                # Preserve the owning Blueprint actor and its other components.
                component.set_static_mesh(None)
                component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
                removed += 1
    return removed


def open_door_frames(actors):
    replaced = 0
    for actor in actors:
        for component in actor.get_components_by_class(u.StaticMeshComponent):
            mesh = component.static_mesh
            path = OPEN_FRAMES.get(mesh.get_name()) if mesh else None
            if path:
                frame = u.load_asset(path)
                assert frame, path
                actor.modify()
                component.modify()
                assert component.set_static_mesh(frame), actor
                replaced += 1
    return replaced


def main():
    only_map = os.environ.get('ASHEN_DOOR_CLEANUP_MAP')
    registry = u.AssetRegistryHelpers.get_asset_registry()
    registry.search_all_assets(True)
    maps = sorted(str(asset.package_name) for asset in registry.get_assets_by_class('World')
                  if str(asset.package_name).startswith('/Game/'))
    if only_map:
        maps = [path for path in maps if path.rsplit('/', 1)[-1] == only_map]
        assert maps, only_map
    for path in maps:
        assert EDITOR.load_level(path), path
        prefix = EDITOR.get_editor_world().get_path_name() + ':'
        actors = [actor for actor in EDITOR.get_all_level_actors() if actor.get_path_name().startswith(prefix)]
        count = remove_door_leaves(actors)
        # Retrieve actors again after destroying standalone leaves.
        count += open_door_frames([actor for actor in EDITOR.get_all_level_actors()
                                   if actor.get_path_name().startswith(prefix)])
        if count:
            # Leaving editor-generated tiles here can make cooked Recast reload stale geometry.
            for actor in actors:
                if isinstance(actor, u.RecastNavMesh):
                    assert EDITOR.destroy_actor(actor), actor
            assert EDITOR.save_current_level(), path
        u.log('AR_DOOR_CLEANUP {} {}'.format(path, count))

    for asset in registry.get_assets_by_class('StaticMesh'):
        name = str(asset.asset_name)
        if not is_wooden_leaf_name(name) and name not in OPEN_FRAMES:
            continue
        for referencer in u.EditorAssetLibrary.find_package_referencers_for_asset(str(asset.object_path), False):
            u.log('AR_DOOR_REFERENCE {} {}'.format(asset.package_name, referencer))


if __name__ == '__main__':
    main()
