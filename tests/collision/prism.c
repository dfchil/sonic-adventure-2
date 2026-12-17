/* A White Jungle prism face, from the two cross products to the contact
 * returned to the ball. The first face sits a quarter unit lower. */
#include "collision/polygon.c"

struct game_state game_state;
struct collision_mesh *collision_mesh_list;

int sweep_prism(NJS_POINT3 *face, Float *result)
{
    static struct polygon planes[2];
    static struct polygon *near[] = {&planes[0], &planes[1]};
    static struct collision_mesh mesh;
    static NJS_OBJECT object;
    static struct polygon_ball ball;
    shz_vec3_t origin = shz_vec3_deref(&face[0]);
    shz_vec3_t a = shz_vec3_sub(shz_vec3_deref(&face[1]), origin);
    shz_vec3_t b = shz_vec3_sub(shz_vec3_deref(&face[2]), origin);
    int i;

    triangle_normal_inline(&face[0].x, &face[1].x, &face[2].x, result);
    result[3] = tri_cross_origin(a, b).z;
    for (i = 0; i < 3; i++) {
        planes[0].vertex[i] = planes[1].vertex[i] = face[i];
        planes[0].vertex[i].y -= 0.25F;
    }
    mesh.object = &object;
    mesh.near = near;
    mesh.near_count = 2;
    collision_mesh_list = &mesh;
    ball.radius = 2.0F;
    ball.pos.x = face[1].x * 0.5F;
    ball.pos.y = face[1].y * 0.5F + 1.0F;
    ball.pos.z = 25.0F;
    ball.speed.y = -0.5F;
    if (!polygon_sweep(&ball, &object, 0, FALSE)) {
        return -1;
    }
    result[4] = ball.hit.normal.z;
    return ball.count == 2 ? ball.hit_index : -2;
}
