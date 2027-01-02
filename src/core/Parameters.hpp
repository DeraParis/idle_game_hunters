#pragma once
#include <string>
#include <vector>

#include "core/Math.hpp"

// Mirrors IA/parameters.json. There are no defaults here: a missing key is an error,
// so the JSON file always shows the full set of values in use.

struct WindowParameters {
    std::string title;
    int width, height;  // when not maximized
    bool maximized;
    bool vsync;
    int msaa_samples;
};

struct ControlParameters {
    std::string forward, backward, left, right, rise, fall, turn_left, turn_right, next_creature, quit;
};

struct CameraParameters {
    Vec3 start_position;
    float start_yaw_degrees, pitch_degrees, field_of_view_degrees;
    float near_plane, far_plane;
    float move_speed, vertical_speed, turn_speed_degrees, smoothing;
    float zoom_fraction;  // of the distance to the ground, for each notch of the mouse wheel
    float zoom_min_step, zoom_max_step;
    float zoom_closest;   // stops at this distance from the ground
    float collision_radius, jump_distance, max_altitude, max_distance_from_center;
};

struct TerrainParameters {
    int seed;            // 0: a new one for each game. In the file: a number, "random" or any word
    bool varied_shapes;  // false: always a disc with mountains everywhere
    float size;
    int cells_per_side;
    float island_radius, coast_irregularity, coast_noise_scale, shore_width;
    float sea_level, sea_depth, plains_height, hill_height, hill_noise_scale;
};

struct MountainParameters {
    int count;
    float height, height_variation, radius, spread, ridge_noise_scale, ridge_strength;
};

struct RiverParameters {
    int count;
    float min_source_height, min_length, min_spacing;
    // The rest of a river comes from the water that runs in it, see Hydraulics.
    float spring_flow;  // at the source, cubic meters per second
    float rain_flow;    // added by each hectare that sends its rain to the river
    float roughness;    // of the bed (Manning): more stones, slower and wider water
    float max_depth;    // creatures wade: no deep water
    float min_half_width, max_half_width, bank_width, bank_height;
};

struct PlainTreeParameters {
    float height_min, height_max, foliage_radius_ratio, trunk_radius_ratio;
    int foliage_layers;
};

struct FruitTreeParameters {
    float trunk_height_min, trunk_height_max, trunk_radius, crown_radius_min, crown_radius_max;
};

struct TreeParameters {
    int plain_tree_count, fruit_tree_count;  // fewer plain trees if the island is too small...
    float room_per_plain_tree;               // ...to give this to each: fertile ground, away from fruit trees, m2
    float min_spacing, min_height_above_sea, max_height_above_sea, max_slope_degrees;
    float river_clearance, grove_noise_scale, grove_strength;
    // How the forests of plain trees have grown, see Forest::growWoods(). Meters.
    int first_trees;            // each one starts a wood
    float seed_distance;        // usual distance between a tree and its children
    float far_seed_chance;      // the wind carries some seeds anywhere: they start other woods
    float spacing_variation;    // up to this part more than min_spacing, by place: dense or light woods
    int clearings;              // old fires, where nothing has grown again
    float clearing_radius_min, clearing_radius_max;
    float fruit_tree_clearing;  // free of plain trees around each fruit tree
    PlainTreeParameters plain_tree;
    FruitTreeParameters fruit_tree;
};

struct FruitParameters {
    int min_per_tree, max_per_tree;     // drawn once for each tree
    float life_seconds, regrow_seconds;  // on the tree, then until a new one replaces it
    float radius;
    std::vector<Vec3> colors;
};

struct SimulationParameters {
    float decisions_per_second;    // movement stays smooth, only the choices are spaced out
    float far_distance;            // creatures farther from the camera...
    float far_updates_per_second;  // ...move this many times per second at most
};

// Common to the creatures that walk. Angles in degrees, distances in meters, times in seconds.
struct CreatureParameters {
    float updates_per_second;  // the drawing is smooth in any case
    float view_angle, view_distance;
    float walk_speed, hurry_speed, stroll_speed, turn_speed, scan_speed;
    float max_slope;
    float shortest_path;   // to leave a place without any known way out
    float memory_time;     // seconds after which a place that it has seen is worth another look
    float walked_radius;    // around its way: where a man does not want to walk again
    float danger_radius;    // around an enemy that it avoids
};

struct GorillaParameters {
    int initial_males, initial_females, min_children, max_children;
    float female_hunger_delay, male_hunger_delay;  // without eating, before it dies
    int female_max_fruits;  // an adult female dies once she has eaten as many
    float growth_time;
    float hungry_male, hungry_female;  // hunger left when it looks for food
    float child_meal_delay, mother_wants_fruit, child_range;
    float attack_distance, give_up_distance;  // of a human that attacks it
    float eat_time, pick_time, mating_time, body_time;
};

struct HumanParameters {
    int initial_males, initial_females, min_children, max_children;
    int few_humans;                      // below this number, brothers and sisters can be a couple
    float initial_life, life_per_fruit;  // also of a new adult
    int female_max_fruits;               // a woman dies once she has eaten as many
    float growth_time;
    bool hunt_gorillas, hunt_goats, hunt_rabbits;  // what the groups go for
    float alone_chance, fighter_chance;  // to win a fight: alone, and added by each other fighter
    float goat_alone_chance, rabbit_alone_chance;  // the same as alone_chance, for the other prey
    int trees_per_house, trees_per_repair;
    float ruin_delay;        // an empty house becomes a ruin
    float tired_after, rest_time;
    // Life left under which they only care about food, not about gorillas; do not start to build; eat when
    // they see a fruit; turn back for one; are more afraid of hunger than of a gorilla.
    float starving, healthy, satisfied, turn_back_life, desperate;
    float run_speed;
    float help_distance;     // in a fight
    float avoid_distance;    // of a gorilla, for a human alone
    float meeting_distance;  // two men that search tell each other where they have been
    float lost_distance;     // a man waits for his partner
    float house_distance, wood_distance, family_distance, waiting_radius;
    float long_walk;         // of a man that searches, before he turns around to look
    float head_angle, head_period;  // he turns his head while he walks
    float house_clearing;    // without trees, around the middle of a new house
    float danger_time, talk_time, talk_delay;
    float eat_time, cut_time, fight_time, body_time;
};

// Goats and rabbits: see Herds.
struct HerdParameters {
    int initial_males, initial_females, min_children, max_children;
    int crowded_home;              // with more of them than this in a home, a couple has only one child
    float run_speed;               // between two homes, and to fight
    float change_home_after;       // seconds in a home without finding a partner
    float life_time, growth_time;  // from the birth; they do not eat
    float fight_distance, fight_time, fight_rest, fight_death_chance;  // the chance is for the loser
    float younger_wins;            // chance of the younger one in a fight; only a loser can die
    float mating_time, body_time;
};
struct GoatParameters : HerdParameters {
    float mountain_height;  // above it, the ground belongs to a mountain: the rabbits never go there
};
struct RabbitParameters : HerdParameters {
    float meadow_size;  // side of a meadow, at most
};

struct BirdParameters {
    int flock_count, min_per_flock, max_per_flock;
    float wingspan;
    std::vector<Vec3> colors;  // one is picked per flock
    float min_speed, max_speed, max_acceleration, flaps_per_second;
    float min_altitude, max_altitude;  // above the ground
    float ceiling_mountain_ratio;      // never higher than this part of mountains.height
    float separation_distance, separation_weight, alignment_weight, cohesion_weight;
    float goal_weight, wander_weight;
    float flight_seconds_min, flight_seconds_max, rest_seconds_min;
    float takeoff_chance_per_second;  // for each resting bird
    float calm_spread_seconds;        // time for a take-off to spread over 10 m
    bool camera_is_threat;
    float threat_distance, threat_min_approach_speed;
    float threat_reaction_seconds;  // a fast threat is noticed this long before it arrives
    float panic_distance;           // too close, even without moving
    float alarm_spread_seconds;     // like calm_spread_seconds, when frightened
};

struct LightingParameters {
    Vec3 sun_direction, sun_color;
    float sun_intensity, ambient_intensity;
    int shadow_map_size;
    float sharp_shadow_distance, shadow_strength, fog_density;
};

struct SightParameters {  // field of view of the selected creature
    Vec3 seen_color, hidden_color;
    float opacity;
};

struct DetailParameters {
    float terrain_distance;  // full detail up to here, halved at every doubling of the distance
    float tree_distance;     // simpler trees beyond this, no fruits beyond three times this
    float creature_distance; // simpler creatures beyond this
    float house_distance;    // simpler houses beyond this
};

// Only for a computer with a dedicated graphics card; the other ones use 'detail'.
struct GraphicsParameters {
    std::string quality;      // "auto": high with a dedicated card, simple without. Or "high", "simple"
    float terrain_distance, tree_distance, creature_distance, house_distance;  // like in 'detail'
    float fur_distance;       // real hairs up to here
    float grass_distance, grass_density, grass_height;  // meters, blades per square meter next to the camera, meters
    float wind;               // 0 for none
    int stones;               // on the slopes of the mountains; only to look at, nothing stops on them
    float exposure, bloom, ambient_occlusion, clouds;
};

struct HudParameters {
    bool show_fps, show_timings;
    std::string font;  // inside the folder of the game
    float fps_update_seconds, text_size, title_size, margin;
    float panel_width, panel_opacity, button_opacity;
    Vec3 panel_color;
    Vec3 text_color;
};

// Exchange with the AI, through the files of the folder IA.
struct AssistantParameters {
    bool run_ai;        // starts with the game, if it is installed
    int ai_threads;     // more = faster answers, but fewer images per second while it thinks
    float log_seconds;  // between two lines about the populations
    float log_hours;    // older lines are removed from the log
    int old_logs;       // logs of earlier games that are kept
    float chat_width;
    Vec3 player_color, ai_color;
};

// Panel at the bottom of the window.
struct GraphParameters {
    float height, text_size;
    float sample_seconds;  // between two counts
    float window_minutes;  // the graph shows only the last ones
    float point_distance;  // between the pointer and the curves that it points at
    std::vector<std::string> shown_at_start;  // names of species
    std::vector<Vec3> colors;                 // one per curve, in the order of the species
};

struct ColorParameters {
    Vec3 sky_top, sky_horizon, sand, grass, dry_grass, rock, snow;
    float snow_height, sand_height;
    Vec3 sea_shallow, sea_deep, river, trunk, plain_tree_foliage, fruit_tree_foliage;
    float foliage_variation;
};

struct Parameters {
    WindowParameters window;
    ControlParameters controls;
    CameraParameters camera;
    TerrainParameters terrain;
    MountainParameters mountains;
    RiverParameters rivers;
    TreeParameters trees;
    FruitParameters fruits;
    SimulationParameters simulation;
    CreatureParameters creatures;
    GorillaParameters gorillas;
    HumanParameters humans;
    GoatParameters goats;
    RabbitParameters rabbits;
    BirdParameters birds;
    LightingParameters lighting;
    SightParameters sight;
    DetailParameters detail;
    GraphicsParameters graphics;
    HudParameters hud;
    AssistantParameters assistant;
    GraphParameters graph;
    ColorParameters colors;
};

// Throws std::runtime_error with a readable message if the file is missing or invalid.
Parameters loadParameters(const std::string& path);
// A number as it is, 0 for "random", or the number that stands for a word. Throws if it is not possible.
int seedOf(const std::string& text);
Parameters parseParameters(const std::string& json);  // the same, from the content of a file
