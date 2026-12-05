#include "TestHelper.h"
#include "Core/SpawnManifest.h"

TEST(a_file_without_manifest_keys_reads_as_not_present) {
    SpawnManifest::Entries entries = { { "#a.#b.Fov", "90" } };
    CHECK(!SpawnManifest::Read(entries).present);
}

TEST(an_empty_manifest_still_writes_counts_so_old_state_is_cleared) {
    SpawnManifest::Entries entries;
    SpawnManifest::Manifest manifest;
    manifest.present = true;
    SpawnManifest::Write(manifest, entries);

    SpawnManifest::Manifest read = SpawnManifest::Read(entries);
    CHECK(read.present);
    CHECK(read.destroyed.empty());
    CHECK(read.spawned.empty());
}

TEST(destroyed_ids_and_spawned_actors_round_trip) {
    SpawnManifest::Manifest manifest;
    manifest.present = true;
    manifest.destroyed = { "L0123", "abc" };

    SpawnManifest::Spawned enemy;
    enemy.id = "id-1";
    enemy.classRef = "Actors/Enemy.staractor";
    enemy.name = "Enemy_Instance";
    enemy.position[0] = 1.5f; enemy.position[1] = -2.0f; enemy.position[2] = 300.25f;
    enemy.rotation[1] = 90.0f;
    enemy.scale[0] = 2.0f; enemy.scale[1] = 2.0f; enemy.scale[2] = 2.0f;
    SpawnManifest::Spawned light;
    light.id = "id-2";
    light.classRef = "PointLightActor";
    light.name = "has = equals";
    manifest.spawned = { enemy, light };

    SpawnManifest::Entries entries;
    SpawnManifest::Write(manifest, entries);
    SpawnManifest::Manifest read = SpawnManifest::Read(entries);

    REQUIRE(read.present);
    REQUIRE(read.destroyed.size() == 2);
    CHECK_EQ_STR(read.destroyed[0], "L0123");
    CHECK_EQ_STR(read.destroyed[1], "abc");
    REQUIRE(read.spawned.size() == 2);
    CHECK_EQ_STR(read.spawned[0].id, "id-1");
    CHECK_EQ_STR(read.spawned[0].classRef, "Actors/Enemy.staractor");
    CHECK_EQ_STR(read.spawned[0].name, "Enemy_Instance");
    CHECK(read.spawned[0].position[0] == 1.5f && read.spawned[0].position[1] == -2.0f && read.spawned[0].position[2] == 300.25f);
    CHECK(read.spawned[0].rotation[1] == 90.0f);
    CHECK(read.spawned[0].scale[2] == 2.0f);
    CHECK_EQ_STR(read.spawned[1].classRef, "PointLightActor");
    CHECK_EQ_STR(read.spawned[1].name, "has = equals");
    CHECK(read.spawned[1].scale[0] == 1.0f);
}

TEST(rewriting_a_shorter_manifest_ignores_leftover_old_entries) {
    SpawnManifest::Entries entries;
    SpawnManifest::Manifest big;
    big.present = true;
    big.destroyed = { "a", "b", "c" };
    SpawnManifest::Write(big, entries);

    SpawnManifest::Manifest small;
    small.present = true;
    small.destroyed = { "x" };
    SpawnManifest::Write(small, entries);

    SpawnManifest::Manifest read = SpawnManifest::Read(entries);
    REQUIRE(read.destroyed.size() == 1);
    CHECK_EQ_STR(read.destroyed[0], "x");
}

TEST(entries_missing_an_id_or_class_are_skipped) {
    SpawnManifest::Entries entries = {
        { "@manifest.spawned.count", "3" },
        { "@manifest.spawned.0.id", "ok" }, { "@manifest.spawned.0.class", "CameraActor" },
        { "@manifest.spawned.1.class", "CameraActor" },
        { "@manifest.spawned.2.id", "no-class" },
    };
    SpawnManifest::Manifest read = SpawnManifest::Read(entries);
    REQUIRE(read.spawned.size() == 1);
    CHECK_EQ_STR(read.spawned[0].id, "ok");
}

TEST(manifest_keys_are_recognized) {
    CHECK(SpawnManifest::IsManifestKey("@manifest.destroyed.count"));
    CHECK(!SpawnManifest::IsManifestKey("#a.#b.Fov"));
    CHECK(!SpawnManifest::IsManifestKey("Player_1.Health"));
}

TEST_MAIN()
