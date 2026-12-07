/* coverage_logic.c — who goes for a batted ball and who covers which base.
 *
 * The game picks one of ten fixed plays by the ball's direction alone. These rules look at
 * where the ball comes down, how it was hit and where the fielders are:
 *
 *   1. The ball's path: from where it comes down, on along its line (far for a ground ball,
 *      a little for a fly). A fielder's reach is his distance to that path.
 *   2. Infield: the infielder with the least reach goes, and any other the ball passes
 *      close by. The pitcher only for a bunt, a slow roller, a ball back at him or a pop-up
 *      at the mound, and then a middle infielder goes too, behind him.
 *   3. A ball over the infield: the nearest infielder goes out toward it (to catch a
 *      short one; behind the outfielder's throw on a long one).
 *   4. Outfield: the outfielder with the least reach goes, and a second one for a ball
 *      between two (and behind any ground ball: backing up).
 *   5. Bases, with who is left: home the catcher; first the first baseman, else the pitcher,
 *      else the second baseman; third the third baseman, else the shortstop; second the
 *      middle infielder away from the ball, else the other.
 *   6. A bunt: pitcher, first and third charge (third stays with a runner on second or
 *      third; the catcher goes late, and stays with a runner on third); second baseman to
 *      first, shortstop to second (third is left open when its baseman charges).
 *
 * During the play (stage 2), once the ball is down and until a fielder has it:
 *
 *   7. The pitcher gives up a ball that is out of the infield or well past him.
 *   8. A fielder on his base goes for a ball that is close and slow, when nobody going for
 *      it is nearer. (The game picks a ball up only within 0x18 of a fielder.)
 *
 * All in whole numbers, so every build decides the same. */
#include "coverage_logic.h"

#define HOME_X 0x700
#define HOME_Y 0xF00
#define MOUND_Y 0xCF0

#define INFIELD_DEPTH   0x480   /* a ball coming down nearer home than this is in the infield */
#define SHORT_DEPTH     0x200   /* ... than this: in front of the infielders, whatever its height */
#define CATCHER_DEPTH   0x40    /* the game's own: this near the plate, the catcher goes */
#define ROLL_GROUND     0x900   /* how far along its line a ground ball is followed */
#define ROLL_FLY        0x180
#define PASS_BY         0x60    /* an infielder this near the path goes for the ball */
#define MOUND_RANGE     0x100   /* a pop-up this near the mound is the pitcher's */
#define SLOW            0x600   /* a ball slower than this (1/256 unit a frame) is a roller */
#define SLOW_DEPTH      0x300
#define PAST            0x180   /* the pitcher gives up a ball this much further out than he is */
#define BESIDE          0xC0    /* a fielder on his base goes for a ball this near, if it is slow */
#define AT_HIS_FEET     0x40    /* ... or this near, whatever its speed */
#define ROLLING         0x400   /* slow: a fielder runs 0x200 to 0x340 */
#define ABOUT_AS_NEAR   0x40
#define GAP             0x180   /* a second outfielder within this of the first's reach goes too */
#define GAP_RANGE       0x280   /* ... if he is this near the path himself */

static long isqrt(long long v) {
    long long r = 0, bit = 1LL << 40;
    while (bit > v) bit >>= 2;
    for (; bit; bit >>= 2) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
    }
    return (long)r;
}

static long dist(cov_pt a, cov_pt b) {
    long long dx = a.x - b.x, dy = a.y - b.y;
    return isqrt(dx * dx + dy * dy);
}

/* Distance from q to the segment a-b */
static long seg_dist(cov_pt q, cov_pt a, cov_pt b) {
    long long ux = b.x - a.x, uy = b.y - a.y, wx = q.x - a.x, wy = q.y - a.y;
    long long len2 = ux * ux + uy * uy, t = wx * ux + wy * uy;
    if (len2 == 0 || t <= 0) return dist(q, a);
    if (t >= len2) return dist(q, b);
    long long cross = wx * uy - wy * ux;
    if (cross < 0) cross = -cross;
    return (long)(cross / isqrt(len2));
}

int coverage_assign(const cov_play_t *p, uint8_t jobs[COV_FIELDERS]) {
    const cov_pt home = { HOME_X, HOME_Y }, mound = { HOME_X, MOUND_Y };
    if (p->land.y > HOME_Y) return 0;

    long depth = dist(p->land, home);
    long speed = isqrt((long long)p->vx * p->vx + (long long)p->vy * p->vy);
    int ground = p->vz <= 0 || depth < SHORT_DEPTH;
    int infield = depth < INFIELD_DEPTH;
    int right = p->land.x >= HOME_X;

    /* the path: on from the landing, along the line from home (or the ball's own speed, for
     * one that comes down at the plate) */
    long long dx = p->land.x - HOME_X, dy = p->land.y - HOME_Y;
    if (depth < 0x20) { dx = p->vx; dy = p->vy; }
    long len = isqrt(dx * dx + dy * dy);
    long roll = ground ? ROLL_GROUND : ROLL_FLY;
    cov_pt end = p->land;
    if (len) { end.x += (int)(dx * roll / len); end.y += (int)(dy * roll / len); }

    long reach[COV_FIELDERS];
    for (int i = 0; i < COV_FIELDERS; i++) reach[i] = seg_dist(p->at[i], p->land, end);

    int chase[COV_FIELDERS] = { 0 };
    for (int i = 0; i < COV_FIELDERS; i++) jobs[i] = COV_KEEP;

    /* ---- the infield ---- */
    static const int k_inf[4] = { COV_1B, COV_2B, COV_3B, COV_SS };
    int near = k_inf[0];
    for (int k = 1; k < 4; k++) if (reach[k_inf[k]] < reach[near]) near = k_inf[k];
    int mid = right ? COV_2B : COV_SS;          /* the middle infielder on the ball's side */

    if (p->bunt) {
        chase[COV_P] = chase[COV_1B] = 1;
        if (!(p->runners & (COV_ON_SECOND | COV_ON_THIRD))) chase[COV_3B] = 1;
    } else if (ground || infield) {
        int pitcher = (speed < SLOW && depth < SLOW_DEPTH)              /* a roller */
                   || (ground && reach[COV_P] <= PASS_BY)               /* back at him */
                   || (!ground && dist(p->land, mound) <= MOUND_RANGE); /* a pop-up at the mound */
        if (pitcher) {
            chase[COV_P] = 1;
            /* behind him: the nearest infielder if the ball passes him close, else the
             * middle infielder on that side */
            chase[reach[near] <= PASS_BY ? near : mid] = 1;
        } else {
            chase[near] = 1;
        }
        for (int k = 0; k < 4; k++) if (reach[k_inf[k]] <= PASS_BY) chase[k_inf[k]] = 1;
    } else {
        chase[near] = 1;        /* a short fly he can get under; else out toward the outfielder */
    }

    /* ---- the outfield ---- */
    static const int k_out[3] = { COV_LF, COV_CF, COV_RF };
    int o1 = k_out[0], o2 = -1;
    for (int k = 1; k < 3; k++) if (reach[k_out[k]] < reach[o1]) o1 = k_out[k];
    for (int k = 0; k < 3; k++) {
        int o = k_out[k];
        if (o != o1 && (o2 < 0 || reach[o] < reach[o2])) o2 = o;
    }
    if (!p->bunt) {
        chase[o1] = 1;
        if (reach[o2] <= reach[o1] + GAP && reach[o2] <= GAP_RANGE) chase[o2] = 1;
    }

    /* ---- the catcher ---- */
    int catcher_goes = (p->bunt || depth < CATCHER_DEPTH) && !(p->runners & COV_ON_THIRD);

    /* ---- the bases, with who is left ---- */
    int taken[COV_FIELDERS];
    for (int i = 0; i < COV_FIELDERS; i++) taken[i] = chase[i];
#define GIVE(who, job) (taken[who] ? 0 : (taken[who] = 1, jobs[who] = (job), 1))
    if (catcher_goes) { taken[COV_C] = 1; jobs[COV_C] = COV_CHASE_LATE; }
    else GIVE(COV_C, COV_HOME);
    (void)(GIVE(COV_1B, COV_FIRST) || GIVE(COV_P, COV_FIRST) || GIVE(COV_2B, COV_FIRST));
    if (p->bunt) (void)GIVE(COV_SS, COV_SECOND);        /* before third, which a charging third baseman leaves */
    (void)(GIVE(COV_3B, COV_THIRD) || GIVE(COV_SS, COV_THIRD));
    if (right) (void)(GIVE(COV_SS, COV_SECOND) || GIVE(COV_2B, COV_SECOND));
    else (void)(GIVE(COV_2B, COV_SECOND) || GIVE(COV_SS, COV_SECOND));
#undef GIVE

    for (int i = 0; i < COV_FIELDERS; i++) {
        if (chase[i]) jobs[i] = COV_CHASE;
        else if (!taken[i] && i <= COV_SS) jobs[i] = COV_STAND;
    }
    return 1;
}

long coverage_dist(cov_pt a, cov_pt b) { return dist(a, b); }

int coverage_pitcher_back(cov_pt ball, cov_pt pitcher) {
    const cov_pt home = { HOME_X, HOME_Y };
    long b = dist(ball, home);
    return b > INFIELD_DEPTH || b > dist(pitcher, home) + PAST;
}

int coverage_leave_base(cov_pt ball, long speed, cov_pt fielder, long nearest_chaser) {
    long d = dist(ball, fielder);
    if (nearest_chaser >= 0 && nearest_chaser <= d + ABOUT_AS_NEAR) return 0;
    return d <= AT_HIS_FEET || (d <= BESIDE && speed <= ROLLING);
}
