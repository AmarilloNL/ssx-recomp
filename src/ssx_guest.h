#pragma once

// Guest functions and data the port hooks or reads, for the game version being built: the disc
// release (v0.0.0.2) or the last title update (v0.0.3.2, built when game-dump/files/default.xexp is
// present; see CMakeLists.txt). The update moves most code; each pair was matched by comparing
// the functions' instructions.
#ifdef SSX_TITLE_UPDATE
#define SSX_GUEST(disc, update) update
#else
#define SSX_GUEST(disc, update) disc
#endif

// Reads VSCR (mfvscr) and returns its NJ bit.
#define SSX_FN_VSCR_NJ SSX_GUEST(sub_83046110, sub_83020DC8)
// Ticks a periodic task (the main loop) once its period has elapsed.
#define SSX_FN_TASK_TICK SSX_GUEST(sub_83047248, sub_83021F00)
#define SSX_FN_TASK_TICK_IMP SSX_GUEST(__imp__sub_83047248, __imp__sub_83021F00)
// The scheduler's clock, (milliseconds + 1) * 1e6.
#define SSX_FN_SCHEDULER_CLOCK SSX_GUEST(sub_83047368, sub_83022020)
// The per-frame throttle.
#define SSX_FN_FRAME_THROTTLE SSX_GUEST(sub_8233D770, sub_8234D770)
#define SSX_FN_FRAME_THROTTLE_IMP SSX_GUEST(__imp__sub_8233D770, __imp__sub_8234D770)
// D3D: blocks on a GPU fence.
#define SSX_FN_FENCE_BLOCK SSX_GUEST(sub_8232C258, sub_8233C258)
#define SSX_FN_FENCE_BLOCK_IMP SSX_GUEST(__imp__sub_8232C258, __imp__sub_8233C258)
// Picks the render size for a quality mode.
#define SSX_FN_RENDER_SIZE SSX_GUEST(sub_82FB6120, sub_82F91568)
#define SSX_FN_RENDER_SIZE_IMP SSX_GUEST(__imp__sub_82FB6120, __imp__sub_82F91568)

// The tuning update check's step that picks the server's version or the save's (title update only).
#define SSX_FN_TUNING_PICK sub_824F6FA0
#define SSX_FN_TUNING_PICK_IMP __imp__sub_824F6FA0
// Loads a database file pair (.vlt + .bin) and builds its collections (title update only).
#define SSX_FN_LOAD_DATABASE sub_8312AB50
#define SSX_FN_LOAD_DATABASE_IMP __imp__sub_8312AB50

// The post effects manager's message handler (issue #38): on 'SETE' it applies the blended effect
// settings (this+360), turning each effect on or off (effect+9). this+460 = the radial (boost) blur.
#define SSX_FN_POST_EFFECTS_APPLY SSX_GUEST(sub_82FD08B0, sub_82FABB38)
#define SSX_FN_POST_EFFECTS_APPLY_IMP SSX_GUEST(__imp__sub_82FD08B0, __imp__sub_82FABB38)

// The HUD (issue #10). The HUD's data provider holds named fields the HUD screens read; the game sets
// its booleans with SetBool(provider, field id, const bool* value). At the start of a ride the HUD setup
// turns the panels on for the event: none of the main ones (score, time, speed, descent) in freeride.
#define SSX_FN_HUD_MODE_SETUP SSX_GUEST(sub_8238BB00, sub_82397658)
#define SSX_FN_HUD_MODE_SETUP_IMP SSX_GUEST(__imp__sub_8238BB00, __imp__sub_82397658)
#define SSX_FN_HUD_SET_BOOL SSX_GUEST(sub_82382588, sub_82391818)
#define SSX_FN_HUD_SET_BOOL_IMP SSX_GUEST(__imp__sub_82382588, __imp__sub_82391818)
#define SSX_HUD_PROVIDER_PTR SSX_GUEST(0x838AB660u, 0x8388F3F0u)
// Field ids: HUD_ScoreActive (the scoring panel: score, tricky and boost meters), HUD_TimeActive,
// HUD_SpeedActive, HUD_DescentActive.
#define SSX_HUD_SCORE_ACTIVE SSX_GUEST(305u, 309u)
#define SSX_HUD_TIME_ACTIVE SSX_GUEST(316u, 320u)
#define SSX_HUD_SPEED_ACTIVE SSX_GUEST(311u, 315u)
#define SSX_HUD_DESCENT_ACTIVE SSX_GUEST(234u, 238u)
// Counts the snowflakes (offline geotags) in one drop's list at startup (issue #9, ssx_snowflakes.cpp).
#define SSX_FN_GEOTAG_COUNT SSX_GUEST(sub_825057F8, sub_824CFF78)
#define SSX_FN_GEOTAG_COUNT_IMP SSX_GUEST(__imp__sub_825057F8, __imp__sub_824CFF78)

// The game's localize(manager, eastl string* out, const char* key, 1), and its manager (issue #9).
#define SSX_FN_LOCALIZE SSX_GUEST(sub_8256A878, sub_82535200)
#define SSX_LOC_MANAGER_PTR SSX_GUEST(0x838CCB4Cu, 0x838AFFFCu)
// Whether the profile has a flag (r3 profile stats, r4 key, r5 kind: 2 for a badge, key
// {fnv1_32(badge name), 1}); returns a bool. Issue #11, ssx_badges.cpp.
#define SSX_FN_PROFILE_HAS SSX_GUEST(sub_82586810, sub_825518B8)
#define SSX_FN_PROFILE_HAS_IMP SSX_GUEST(__imp__sub_82586810, __imp__sub_825518B8)

// Vtable of the main loop's periodic task.
#define SSX_VTABLE_MAIN_LOOP_TASK SSX_GUEST(0x82007738u, 0x82007840u)
// ...and of the game's logic task (30 a second), whose thread runs the menus and works on the profile.
#define SSX_VTABLE_LOGIC_TASK SSX_GUEST(0x820079A8u, 0x82007AB0u)

// The rider's boost and Tricky update, once a frame (issue #21, ssx_cheats.cpp; this = r3, same
// field offsets in both versions).
#define SSX_FN_BOOST_UPDATE SSX_GUEST(sub_82CED2E8, sub_82CC8850)
#define SSX_FN_BOOST_UPDATE_IMP SSX_GUEST(__imp__sub_82CED2E8, __imp__sub_82CC8850)

// The profile's credits (key 'BILL', ssx_cheats.cpp): every change (amount r4, a purchase's is negative)
// goes through the first, which adds it to the profile (sub_824A9DF8 / sub_82475E38) and to the menus'
// credits; the second is the getter the menus and stores use (profile r3, credits in r3).
#define SSX_FN_CHANGE_CREDITS SSX_GUEST(sub_82402000, sub_823DB560)
#define SSX_FN_CHANGE_CREDITS_IMP SSX_GUEST(__imp__sub_82402000, __imp__sub_823DB560)
// A rewind is used up: the rider's rewind component (r3) takes one off its count of rewinds left
// ([r3+240], published as the rider stat the HUD's rewind icons show); it returns at once when the drop's
// rewinds are infinite ([r3+148] points at that flag, as in a race).
#define SSX_FN_USE_REWIND SSX_GUEST(sub_82CF30E0, sub_82CCE650)
#define SSX_FN_USE_REWIND_IMP SSX_GUEST(__imp__sub_82CF30E0, __imp__sub_82CCE650)
// ...and its check "can the rider rewind now?" (r3 the same component; answers r3 1 or 0): yes while rewinds
// are infinite or left, or a rewind is still going on. Called by the rewind update when LB has started one.
#define SSX_FN_CAN_REWIND SSX_GUEST(sub_82CF3028, sub_82CCE598)
#define SSX_FN_CAN_REWIND_IMP SSX_GUEST(__imp__sub_82CF3028, __imp__sub_82CCE598)
// ...and its update, once a frame (r3 the same component): a state ([r3+228]) and the time in it ([r3+232], a
// float, 60 a second). LB (held: the byte [r3+128] points at when [[r3+124]] is set, else [r3+120]'s) starts
// state 0; when the rider can't rewind, that leads to state 6, which slows time down along a curve until its
// time passes the tuning's limit (about a second), then sets state 8 and the time to 0.
#define SSX_FN_REWIND_UPDATE SSX_GUEST(sub_82CF3428, sub_82CCE998)
#define SSX_FN_REWIND_UPDATE_IMP SSX_GUEST(__imp__sub_82CF3428, __imp__sub_82CCE998)
// The ride camera's setup, once a ride (node r4): its ports, among them CameraType (SSX_CAMERA_TYPE_PORT)
// and CameraTypeReverse (SSX_CAMERA_REVERSE_PORT, the reverse camera's type).
#define SSX_FN_CAMERA_SETUP SSX_GUEST(sub_82CB37D8, sub_82C8EBD8)
#define SSX_FN_CAMERA_SETUP_IMP SSX_GUEST(__imp__sub_82CB37D8, __imp__sub_82C8EBD8)
#define SSX_CAMERA_TYPE_PORT 60u
#define SSX_CAMERA_REVERSE_PORT 132u
// The behaviour graphs' values: the address of an instance's value for a port, made writable
// (r3 the instance's values, r4 the port).
#define SSX_FN_ATTR_WRITABLE SSX_GUEST(sub_831A58E8, sub_831825D0)
#define SSX_FN_ATTR_WRITABLE_IMP SSX_GUEST(__imp__sub_831A58E8, __imp__sub_831825D0)
// The in-ride HUD's update, once a frame (this r3): [this+144] is the rider's stats object, stat N's
// value at *[stats + (N+1)*4] (N in the game's own sorted stat list, e.g. 148 FLT_Armour).
#define SSX_FN_HUD_UPDATE SSX_GUEST(sub_824C8DB0, sub_82492D28)
#define SSX_FN_HUD_UPDATE_IMP SSX_GUEST(__imp__sub_824C8DB0, __imp__sub_82492D28)
// The rider's cold, once a frame (Antarctica; this r3): pointers to the core temperature ([r3+0x20190],
// the FLT_InternalTemperature stat), its maximum ([r3+0x20194], 185) and the cold taken so far
// ([r3+0x2019C]); the maximum is 1 minus that cold, the temperature can't go above the maximum.
#define SSX_FN_COLD_UPDATE SSX_GUEST(sub_82CF83B0, sub_82CD3970)
#define SSX_FN_COLD_UPDATE_IMP SSX_GUEST(__imp__sub_82CF83B0, __imp__sub_82CD3970)
#define SSX_FN_GET_CREDITS SSX_GUEST(sub_824A7910, sub_82473950)
#define SSX_FN_GET_CREDITS_IMP SSX_GUEST(__imp__sub_824A7910, __imp__sub_82473950)
// The add the change above makes: profile r3, amount r4, r5 1 to count it as earned too (key 'EARN').
#define SSX_FN_ADD_CREDITS SSX_GUEST(sub_824A9DF8, sub_82475E38)
// ...and how it then hands the menus their credits: SetInt(*SSX_MENU_DATA, SSX_MENU_ID_CREDITS, &value).
#define SSX_FN_MENU_SET_CREDITS SSX_GUEST(sub_8239FE40, sub_8256A820)
#define SSX_MENU_DATA SSX_GUEST(0x838AB660u, 0x8388F3F0u)
#define SSX_MENU_ID_CREDITS SSX_GUEST(552u, 571u)
// The getter's callers that put the credits on screen (their return addresses), each handing the value to the
// menus as above: the menus' refresh, the change above after a purchase, the results screen's credits before
// the drop (RESULT_MoneyPrevious), and (title update only) the update of the credits shown at the top of the
// menus; the disc's adds the credits still to show to those shown, without reading the profile.
#define SSX_CREDITS_SHOWN_REFRESH SSX_GUEST(0x82393A98u, 0x8239BCE8u)
#define SSX_CREDITS_SHOWN_CHANGE SSX_GUEST(0x82402078u, 0x823DB5D8u)
#define SSX_CREDITS_SHOWN_RESULTS SSX_GUEST(0x8251D74Cu, 0x824E7F64u)
#define SSX_CREDITS_SHOWN_TOP SSX_GUEST(0u, 0x82585228u)
// Rider levels (issue #43, ssx_cheats.cpp). The game's services object (*SSX_SERVICES_PTR): +72 its components
// (GetComponent(id) at vtable +4), +3944 the profile (as the credits functions above get it), +3980 the rider
// levels. A rider's saved stats are columns of the profile (profile r3, rider id r4, column r5): 0 the XP
// (MONEYEARNED, the credits the rider earned), 1 the XP a bought level starts from (NEXTLEVELOFFSET), 2 the
// highest level reached, 3 the highest level bought. GET (r6 int* out; answers r3 1 when read), SET (r6 the
// value, as the level purchase sets 1 and 3) and ADD (r6 the amount; the XP only goes up), as the results screen
// adds a drop's XP.
#define SSX_SERVICES_PTR SSX_GUEST(0x837DB9D8u, 0x837BC260u)
#define SSX_FN_RIDER_STAT_GET SSX_GUEST(sub_824A8A28, sub_82474A68)
#define SSX_FN_RIDER_STAT_SET SSX_GUEST(sub_824A9840, sub_82475880)
#define SSX_FN_RIDER_STAT_ADD SSX_GUEST(sub_824A9A00, sub_82475A40)
// The level of a rider (r3 the rider levels, r4 the rider id, r5 int[2] out: the level from 0, the percent of
// it done); it also notes a new highest level, as every screen that shows a level does.
#define SSX_FN_RIDER_LEVEL SSX_GUEST(sub_82490208, sub_82459380)
// The riders: the loadout component (id 0x6CB2D833) keeps what the profile owns at +156, a list per kind of item
// (kind 5 the riders) at +12 + kind * 16 (its start, and +4 its end; 8 bytes an entry, the item id first). Its
// vtable +12 gets an item (r3 the owned list, r4 the kind, r5 the id, r6 an item; answers r3 1 if found): a rider's
// +36 the rider id, +48 and +52 the start and end of the name the menus show. The item's constructor and
// destructor (r3 the item). The list is empty until a save is loaded.
#define SSX_FN_ITEM_INIT SSX_GUEST(sub_8239F478, sub_823A2320)
#define SSX_FN_ITEM_FREE SSX_GUEST(sub_8236D3F0, sub_8237D168)
// The level tables, read as the level function reads them: a database instance (16 bytes) made by INIT (r3 the
// instance, r4 the collection FIND (r3 &key B, r4 &key A) returns, r5 0) and freed by FREE (r3); AT (r3 the
// instance, r4 &key, r5 the index) answers a pointer to an entry, 0 past the end; COUNT (r3 the instance) the
// number of levels. The keys are the game's own, in these globals: the collection's two, the XP that completes
// each level (6,000 for level 1) and the credits to buy each level (0 when it doesn't have to be bought).
#define SSX_FN_DB_FIND SSX_GUEST(sub_8313F3E0, sub_8311C1C0)
#define SSX_FN_DB_INIT SSX_GUEST(sub_8313ABD8, sub_831179B8)
#define SSX_FN_DB_AT SSX_GUEST(sub_8313E240, sub_8311B020)
#define SSX_FN_DB_FREE SSX_GUEST(sub_8313ACD0, sub_83117AB0)
#define SSX_FN_LEVEL_COUNT SSX_GUEST(sub_82499A58, sub_82462CB8)
#define SSX_KEY_LEVELS_A SSX_GUEST(0x837E7CB0u, 0x837C9A7Cu)
#define SSX_KEY_LEVELS_B SSX_GUEST(0x837E7A90u, 0x837C985Cu)
#define SSX_KEY_LEVEL_XP SSX_GUEST(0x837E7AE8u, 0x837C98B4u)
#define SSX_KEY_LEVEL_PRICE SSX_GUEST(0x837E7AE4u, 0x837C98B0u)
// The store's check before a purchase (r3 this, r4 the items, r5 the one bought; answers r3 1 when there
// aren't enough credits, after it has put up the "need more credits" message): it compares the price with
// the credits shown in the menus, not the profile's.
#define SSX_FN_STORE_CHECK_CREDITS SSX_GUEST(sub_825F6FC0, sub_825C4868)
#define SSX_FN_STORE_CHECK_CREDITS_IMP SSX_GUEST(__imp__sub_825F6FC0, __imp__sub_825C4868)

// The equipment menus' item lists, 172 bytes an item: [+100] the level, [+108] and [+116] the game's order
// (highest first: a rider's or board's rank, then rarity), [+120] a gear item's type (1 wingsuit, 2 ice axes,
// 3 armour, 6 headlamp, ...). The first builds a category's owned row and the store's (r4 the category, 2 the
// gear; for gear it then puts the best item of each type first, the types most useful on the drop first);
// the second updates a category (r4 the same) and sorts its full list, the one "View More" shows, with
// only the game's order. Both sort with the third (begin r3, end r4, compare r5), used only for these lists.
#define SSX_FN_EQUIP_LISTS_BUILD SSX_GUEST(sub_8248EB80, sub_82457CF8)
#define SSX_FN_EQUIP_LISTS_BUILD_IMP SSX_GUEST(__imp__sub_8248EB80, __imp__sub_82457CF8)
#define SSX_FN_EQUIP_LISTS_UPDATE SSX_GUEST(sub_824943F0, sub_8245D568)
#define SSX_FN_EQUIP_LISTS_UPDATE_IMP SSX_GUEST(__imp__sub_824943F0, __imp__sub_8245D568)
#define SSX_FN_EQUIP_LIST_SORT SSX_GUEST(sub_8249BBA8, sub_82464E50)
#define SSX_FN_EQUIP_LIST_SORT_IMP SSX_GUEST(__imp__sub_8249BBA8, __imp__sub_82464E50)
// The rider's trick scoring (this r3; same fields in both versions): [r3+264] points at the combo's trick
// count, [r3+280] at its points, [r3+596] at the multiplier level. Each frame the scoring update first
// checks for a wipeout (the first, r4 a flag it sets): when [r3+300] and [r3+308] are set it loses the
// combo (its points are cleared without the combo bonus) and ends Tricky. Later the update adds a frame's
// points (the second: f1 points, r5 1 when the combo's time is up: then it also adds the combo bonus,
// points x (multiplier level + 1), and clears the combo). Both report the combo's end with the third
// (r5 1 banked, 0 lost), which tells the HUD.
#define SSX_FN_SCORE_WIPEOUT SSX_GUEST(sub_82CF12A0, sub_82CCC808)
#define SSX_FN_SCORE_WIPEOUT_IMP SSX_GUEST(__imp__sub_82CF12A0, __imp__sub_82CCC808)
#define SSX_FN_SCORE_ADD SSX_GUEST(sub_82CF0968, sub_82CCBED0)
#define SSX_FN_COMBO_ENDED SSX_GUEST(sub_82CEFEB0, sub_82CCB418)
#define SSX_FN_COMBO_ENDED_IMP SSX_GUEST(__imp__sub_82CEFEB0, __imp__sub_82CCB418)
// The multiplier level ([r3+596]) after a trick or a frame: up one for a big enough trick while flowing, down
// one when the flow stops (at once, or as its timer runs out), between -1 and 19.
#define SSX_FN_FLOW_UPDATE SSX_GUEST(sub_82CED030, sub_82CC8598)
#define SSX_FN_FLOW_UPDATE_IMP SSX_GUEST(__imp__sub_82CED030, __imp__sub_82CC8598)
// A gear stat of the rider's outfit (loadout r3, stat r4 -> r3): the sum of that stat's points over the 15 items
// worn (each lists up to 6 stat, points pairs). Stats 0-25 are the gear's (board speed to pulse goggles),
// 26-36 its perks (30 glowing, 34 big head, 35 big hands, 36 both). At the start of a ride each is divided
// by its maximum (100 in both versions), at most 1, and the rider's tuning is set between a worst and a
// best one by these.
#define SSX_FN_GEAR_STAT SSX_GUEST(sub_82C64778, sub_82C3FB78)
#define SSX_FN_GEAR_STAT_IMP SSX_GUEST(__imp__sub_82C64778, __imp__sub_82C3FB78)
// The game's effect loader (ssx_shaders.cpp): out slot r3 (the effect, referenced), name r5 ("terrain_default.fx":
// loads data\xenon\shaders\terrain_default.fxo, or finds it loaded).
#define SSX_FN_LOAD_EFFECT SSX_GUEST(sub_829E5548, sub_829B53D0)
#define SSX_FN_LOAD_EFFECT_IMP SSX_GUEST(__imp__sub_829E5548, __imp__sub_829B53D0)
// The menus' and HUD's shader builder (ssx_shaders.cpp): this r3, r4 = an entry of its variant table (36 4-byte
// entries at SSX_UI_SHADER_TABLE), r5 = 1 for the variant without the colour transform. It writes the variant's
// HLSL and compiles it with the compiler built into the game, at run time (the shaders aren't in any effect).
#define SSX_FN_UI_SHADER_BUILD SSX_GUEST(sub_82737370, sub_82706F38)
#define SSX_FN_UI_SHADER_BUILD_IMP SSX_GUEST(__imp__sub_82737370, __imp__sub_82706F38)
#define SSX_UI_SHADER_TABLE SSX_GUEST(0x83813DD0u, 0x837F74D0u)
#define SSX_UI_SHADER_VARIANTS 36u
// D3D's CreateVertexShader (r3 the shader container, 0x102A1101): the UI builder's shaders come through it.
#define SSX_FN_CREATE_VERTEX_SHADER SSX_GUEST(sub_827D5DA0, sub_827A5830)
#define SSX_FN_CREATE_VERTEX_SHADER_IMP SSX_GUEST(__imp__sub_827D5DA0, __imp__sub_827A5830)
// Its pixel shader builder (same this r3; r4 = a key of its 12-key table at SSX_UI_PIXEL_KEYS, ORed with 4 more
// bits), and the engine's pixel shader object made from the compiled container (r3, 0x102A1100).
#define SSX_FN_UI_PIXEL_BUILD SSX_GUEST(sub_827374B8, sub_82707080)
#define SSX_UI_PIXEL_KEYS SSX_GUEST(0x83813E60u, 0x837F7560u)
#define SSX_UI_PIXEL_KEY_COUNT 12u
#define SSX_FN_PIXEL_SHADER_OBJECT SSX_GUEST(sub_8232D5C8, sub_8233D5C8)
#define SSX_FN_PIXEL_SHADER_OBJECT_IMP SSX_GUEST(__imp__sub_8232D5C8, __imp__sub_8233D5C8)
// A wingsuit flight's node of the rider's behaviour graph, once a frame while flying (node r4, [r4+48] its
// ports): it adds the frame to the time flown (port +216) and reads its three curves (ports +192, +196, +200)
// at the share of the flight flown so far (0 at the start), which it also publishes as the wingsuit meter
// (port +44; stat 232 FLT_WingsuitUsePercentage, the HUD's). The lift fades as that share grows. The curves
// are read through the second (out r3, curve r4, in r5: a vector of that share).
#define SSX_FN_WING_FLIGHT SSX_GUEST(sub_82CB9770, sub_82C94B78)
#define SSX_FN_WING_FLIGHT_IMP SSX_GUEST(__imp__sub_82CB9770, __imp__sub_82C94B78)
#define SSX_FN_CURVE_EVAL SSX_GUEST(sub_82C7B420, sub_82C567F0)
#define SSX_FN_CURVE_EVAL_IMP SSX_GUEST(__imp__sub_82C7B420, __imp__sub_82C567F0)
// The rider's out-of-bounds correction, once a frame (rider r3): unless [r3+0x20380] points at a set byte (stat 23,
// the game's switch for it), it looks the rider's position up in the drop's map of where the course is and pushes
// the rider back from the cells outside it.
#define SSX_FN_OOB_CORRECTION SSX_GUEST(sub_82CF7A70, sub_82CD3080)
#define SSX_FN_OOB_CORRECTION_IMP SSX_GUEST(__imp__sub_82CF7A70, __imp__sub_82CD3080)
// The rider's lowest ground height, once a frame (rider r3): while the rider rides on the ground (the bytes
// [r3+0x200B4] clear, [r3+0x20128], [r3+0x20308], [r3+0x200B8] and [r3+0x202D8] point at set), the float
// [r3+0x201EC] points at becomes the lower of itself and the rider's height (the float at [r3+0x20094] + 36).
// The rider counts as riding uphill, slowed down and with less boost, the higher they are above it.
#define SSX_FN_LOWEST_GROUND SSX_GUEST(sub_82CF79A8, sub_82CD2FB8)
#define SSX_FN_LOWEST_GROUND_IMP SSX_GUEST(__imp__sub_82CF79A8, __imp__sub_82CD2FB8)
// The rider's per-frame copy of the scene's values into its own (rider r3), among them the death plane's: the
// byte [r3+0x201F4] points at (stat 47, BLN_TriggerDeathByDeathPlane) is set while the rider is past one of the
// drop's death planes (falling into a pit, for one), and the death follows from it (stat 100,
// BLN_DeadByDeathPlane at [r3+0x201F0]; "Try again", or a rewind).
#define SSX_FN_RIDER_SCENE_VALUES SSX_GUEST(sub_82CF5188, sub_82CD06F8)
#define SSX_FN_RIDER_SCENE_VALUES_IMP SSX_GUEST(__imp__sub_82CF5188, __imp__sub_82CD06F8)
// The sky scattering's per-frame blend toward the drop's weather (r3 the scattering, f1 the frame time); see the
// no whiteout cheat for its fields.
#define SSX_FN_SCATTER_BLEND SSX_GUEST(sub_82FE5128, sub_82FBFE70)
#define SSX_FN_SCATTER_BLEND_IMP SSX_GUEST(__imp__sub_82FE5128, __imp__sub_82FBFE70)
// Looks up an attribute of a database collection (r3 the result, r4 the collection, r5 the attribute's key); the
// value's address is then at [r3+12]. The lighting presets are read through it when a drop loads.
#define SSX_FN_ATTR_LOOKUP SSX_GUEST(sub_83140928, sub_8311D708)
#define SSX_FN_ATTR_LOOKUP_IMP SSX_GUEST(__imp__sub_83140928, __imp__sub_8311D708)
// A view camera's lens is set (r3 the camera; f1 field of view, f2 aspect, f3 near, f4 far: stored at
// [r3+4], [r3+8], [r3+12], [r3+16]); its projection and culling are built from them. The camera's size
// update (from the screen's width and height) calls one or the other, by the camera's byte [r3+20].
#define SSX_FN_CAMERA_SET_LENS SSX_GUEST(sub_82EE9EE0, sub_82EC5068)
#define SSX_FN_CAMERA_SET_LENS_IMP SSX_GUEST(__imp__sub_82EE9EE0, __imp__sub_82EC5068)
#define SSX_FN_CAMERA_SET_LENS_ALT SSX_GUEST(sub_82EE9F00, sub_82EC5088)
#define SSX_FN_CAMERA_SET_LENS_ALT_IMP SSX_GUEST(__imp__sub_82EE9F00, __imp__sub_82EC5088)
// Copies one of the frame's views into the culling (r3 the culling, r4 the view: 0 the camera, 1-3 the
// shadow cascades; ssx_lod.cpp).
#define SSX_FN_CULL_SET_VIEW SSX_GUEST(sub_82D45FE8, sub_82D214B0)
#define SSX_FN_CULL_SET_VIEW_IMP SSX_GUEST(__imp__sub_82D45FE8, __imp__sub_82D214B0)
// The detailed terrain (ssx_draw_distance.cpp): picks the pieces to draw for a view; how far it is drawn
// and streamed (floats, metres); and the slope of the line by which the simple terrain behind it stops
// being pushed back.
#define SSX_FN_TERRAIN_COLLECT SSX_GUEST(sub_829BD4F0, sub_8298D4F0)
#define SSX_FN_TERRAIN_COLLECT_IMP SSX_GUEST(__imp__sub_829BD4F0, __imp__sub_8298D4F0)
#define SSX_TERRAIN_DRAW_DISTANCE SSX_GUEST(0x8210FA7Cu, 0x82116B24u)
#define SSX_TERRAIN_STREAM_DISTANCE SSX_GUEST(0x8210CE04u, 0x82113EBCu)
#define SSX_TERRAIN_FADE_SLOPE SSX_GUEST(0x8211206Cu, 0x8211910Cu)
// The script globals' read check: raises "attempt to read undefined global variable" for a name that
// was never defined. (r3 = the script state; arg 2 = the name.) Its string reader (lua_tolstring).
#define SSX_FN_LUA_UNDEFINED_GLOBAL SSX_GUEST(sub_83442848, sub_8341EC58)
#define SSX_FN_LUA_UNDEFINED_GLOBAL_IMP SSX_GUEST(__imp__sub_83442848, __imp__sub_8341EC58)
#define SSX_FN_LUA_TOLSTRING SSX_GUEST(sub_82A970A0, sub_82A66D98)
