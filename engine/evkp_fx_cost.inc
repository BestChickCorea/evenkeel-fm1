/* written by tools/pocket_cost --fx: ns a sample for each effect type on the desktop computer the load model is
 * scaled from (each unit alone, less the rack's own 5 ns); the reverb-unit types twice: at the full rate where
 * their delays fit, and at half the rate */
#define EVKP_FX_RACK_NS 5.5f
static const float kCostMod[5] = {0, 27, 28, 51, 15};
static const float kCostRev[41] = {0, 65, 65, 65, 63, 64, 65, 64, 64, 12, 13, 13, 14, 13, 16, 60, 54, 90, 95, 58, 95, 94, 68, 67, 76, 10, 16, 17, 13, 15, 16, 82, 23, 23, 14, 12, 11, 20, 106, 66, 67};
static const float kCostRevHalf[41] = {0, 66, 64, 65, 63, 64, 64, 64, 64, 31, 30, 13, 14, 13, 16, 59, 54, 92, 90, 52, 69, 71, 66, 67, 73, 12, 14, 34, 12, 13, 30, 82, 22, 23, 14, 12, 12, 19, 106, 66, 67};
