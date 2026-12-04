/* near_add's lists: a target near player 0's or player 1's record joins that
 * player's list, which ends in a null, and a target near a player's record of
 * neither player joins no list and leaves that record's work as it was */
#include <assert.h>
#include <string.h>

#include "collision/collision.c"

struct task_work *player_work[PLAYER_SLOTS];

int main(void)
{
    static struct collision_work player_record;
    static struct collision_work target_record;
    static struct task_work players[3];
    static struct task_work target;
    static struct task_work ring;
    struct task_work before;

    player_record.kind = COLLISION_PLAYER;
    target_record.flags = COLLISION_TARGET;
    players[0].collision = &player_record;
    players[1].collision = &player_record;
    players[2].collision = &player_record;
    target.collision = &target_record;
    ring.collision = &target_record;
    ring.id = WORK_ID_RING;
    player_work[0] = &players[0];
    player_work[1] = &players[1];
    near_clear();

    before = players[2];
    near_add(&players[2], &target, 1.0F);
    near_add(&players[2], &ring, 1.0F);
    assert(memcmp(&players[2], &before, sizeof(before)) == 0);
    assert(near_target_count == 0 && near_ring_count == 0);
    assert(near_target_count_player1 == 0 && near_ring_count_player1 == 0);
    assert(near_targets[0].work == NULL && near_rings[0].work == NULL);
    assert(near_targets_player1[0].work == NULL);
    assert(near_rings_player1[0].work == NULL);

    near_add(&players[0], &target, 2.0F);
    assert(near_target_count == 1 && near_targets[0].work == &target);
    assert(near_targets[0].distance == 2.0F && near_targets[1].work == NULL);
    near_add(&players[1], &ring, 3.0F);
    assert(near_ring_count_player1 == 1 && near_rings_player1[0].work == &ring);
    assert(near_rings_player1[0].distance == 3.0F);
    assert(near_rings_player1[1].work == NULL);
    assert(near_ring_count == 0 && near_target_count_player1 == 0);
    return 0;
}
