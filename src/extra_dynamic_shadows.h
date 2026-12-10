// Extra dynamic shadows (FusionFix 5.1.2 shadows.ixx): clears the IDE
// no_shadow / static_shadow_1 / static_shadow_2 flags on selected models so
// bridges, fire escapes, fences, elevated rail tracks, foliage, and
// optionally roads cast real moving shadows when FusionFix shaders are active.
//   GTAIV_EXTRA_DYNAMIC_SHADOWS=0|1|2|3 (or off|vegetation|props|all; default 2):
//     0: off
//     1: extra vegetation
//     2: vegetation + props/bridges/fences/tracks (FusionFix default)
//     3: all above + road/coast/det meshes
#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>

namespace recomp::gen {

constexpr uint32_t kModelFlagNoShadow = 1u << 13;
constexpr uint32_t kModelFlagStaticShadow1 = 1u << 22;
constexpr uint32_t kModelFlagStaticShadow2 = 1u << 23;
constexpr uint32_t kModelFlagClearShadowMask =
    kModelFlagNoShadow | kModelFlagStaticShadow1 | kModelFlagStaticShadow2;

inline int ParseExtraDynamicShadowsMode(const char* env) {
  if (!env || !*env) return 2;
  std::string lower(env);
  for (char& c : lower) c = char(std::tolower(static_cast<unsigned char>(c)));
  if (lower == "0" || lower == "off" || lower == "false" || lower == "no") return 0;
  if (lower == "1" || lower == "vegetation" || lower == "veg") return 1;
  if (lower == "2" || lower == "props" || lower == "default" || lower == "on" || lower == "true") return 2;
  if (lower == "3" || lower == "all" || lower == "roads") return 3;
  return 2;
}

inline bool MatchesExtraDynamicShadowModel(std::string_view model_name, int mode) {
  if (mode <= 0 || model_name.empty()) return false;
  std::string lower(model_name);
  for (char& c : lower) c = char(std::tolower(static_cast<unsigned char>(c)));

  auto contains_any = [&](const auto& list) {
    for (std::string_view needle : list) {
      if (lower.find(needle) != std::string::npos) return true;
    }
    return false;
  };

  if (mode >= 1) {
    static constexpr std::string_view kVegetation[] = {
        "ag_bigandbushy", "ag_bigandbushygrn", "azalea_md_ingame", "azalea_md_ingame_06",
        "azalea_md_ingame_2", "bholly_md_ingame", "bholly_md_ingame_2", "bholly_md_s_ingame_2",
        "c_fern_md_ingame_2",
    };
    if (contains_any(kVegetation)) return true;
  }

  if (mode >= 2) {
    static constexpr std::string_view kMisc[] = {
        "am_qm_eltrntrk1b", "am_qm_eltrntrk2b", "am_qm_eltrntrk3b", "am_qm_eltrntrk4b",
        "am_qm_fm4trkb", "am_qm_ho4trkb", "bkn_ltrn_bkslin02b", "bkn_ltrn_bkslin03b",
        "bkn_ltrn_bkslin04b", "bkn_ltrn_bkslin05b", "bkn_ltrn_qwslin02b", "bkn_ltrn_qwslin03b",
        "bx_eltrain_5a", "bx_eltrain_6a", "bx_eltrain_7a", "bx_eltrain_10a",
        "bxw_el_lights", "bxw_el_lights2", "bxw_el_mesh", "el_lights01",
        "el_lights02", "el_lights02a", "el_lights04", "mbridge_lt10_bkn",
        "mbridge_lt10_bknb", "qw2_track0_d", "qw2_track1_d", "qw2_track2_d",
        "qw2_track3_d", "qw2_track4_d", "qw2_track5_d", "qw2_track6_d",
        "qw2_track7_d", "qw_track9_d", "qw_track10_d", "qw_track11_d",
        "qw_track16_d", "qw_track16b_d", "rail01_qe_01b", "rail01_qe_02b",
        "rail05ax_ksun_01op", "rail08_ks2un_01b", "rail08a_ks2un_01b", "rail08c_ks2un_01b",
        "rail09c_ksun_01op", "rail10a_ksun_01op", "railtrack_02_mh5", "railtrack_03_mh5",
        "railtrack_04_mh5", "railtrack_05_mh5", "railtrack_06_mh5", "railtrack_07_mh5",
        "et_oldrailbits02", "railtnnl2_dtl1_mh5", "railtrck2_dtl1_mh5", "railtrck2_dtl2_mh5",
        "njdock_grasstrack", "njdock_grasstrack01", "bx_firescape", "fire_esc_1",
        "fire_esc_1b", "fire_esc_2", "fire_esc_2_steps", "fire_esc_2b",
        "fire_esc_4", "fire_esc_4b", "fire_esc_5", "fire_esc_5b",
        "fire_esc_6", "fire_esc_6b", "fire_esc_7", "fire_esc_7b",
        "fire_esc_8", "fire_esc_8b", "fire_esc_9", "fire_esc_9b",
        "fire_esc_10", "fire_esc_10b", "fire_esc_11", "fire_esc_11b",
        "fire_esc_11c", "fire_esc_12b", "ironsteps_mh12", "bxw_wii_ladders",
        "fence", "gatepillara_mh4", "gatepillarb_mh4", "gatepillarc_mh4",
        "gatepillard_mh4", "gravegates_mh10", "gravegates_mh11", "hp_gate_brriers",
        "uni_gatea_mh4", "uni_gateb_mh4", "pedbridge2d2_mh8", "pedbridge2d_mh8",
        "pedbridged_mh8", "rodabridge1d_mh4", "warbridge1d_mh8", "warbridge1d2_mh8",
        "warbridge2d_mh8", "warbridge3d_mh8", "coast_d_03_mh8", "coast_d_06_mh8",
        "coast_d_08_mh8", "coast_d_09_mh8", "coast_d_10_mh8", "coast_d_11_mh8",
        "coast_d_21_mh8", "coast_d_26_mh8", "coast_d_27_mh8", "coast_d_28_mh8",
        "coast_d_34_mh8", "coast_d_35_mh8", "coast_d_36_mh8", "coast_d_37_mh8",
        "hlmcoast11d_mh12", "hlmcoastrd2_mh12", "bxw_coastland8", "bxe2_cstrocks_ng",
        "05_01_dtl1_mh5", "05_02_dtl1_mh5", "05_03_dtl1_mh5", "05_04_dtl1_mh5",
        "08_bld05dtl_mh5", "24resibuild1_dtl_mh5", "resid_12-2_mh4", "resid_12-5_mh4",
        "resi_builds8d_34_mh4", "resi_yfrontd_mh4", "bkn_bit04", "dockbrookn_01",
        "dockbrookn_wall", "dumbo_bstep_bkn", "dumbolisted_bkn03", "dumbofront_bkn",
        "dumborock01_bkn", "dumborock02_bkn", "lod_tg_f_n01", "mh_roadbuit_bkn",
        "tg_f_n", "cj_mh_cp_post1", "concblock01_mh12", "concblock02_mh12",
        "concblock03_mh12", "seawall_det2_mh12", "seawall_det4_mh12", "seawall_det4c_mh12",
        "seawall_det5_mh12", "wii_bboard", "block03det_mh10", "5thavten01det_dc9",
        "hk_cnrten01det_mh3", "hk_crmten5x7det_mh3", "hk_crntenbrn1det_mh3", "hk_redten3x4det_mh3",
        "hk_redten4x4det_mh3", "soho_bank01det_mh2", "litaly_ten22det_mh2", "litaly_ten23det_mh2",
        "litaly_tendet21_mh2", "litaly_tendet24_mh2", "litaly_tendet25_mh2", "lty2_ten01d02_mh2",
        "lty2_ten02d1_mh2", "lty2_ten02d2_mh2", "soho_ten12det_mh2", "soho_ten21det_mh2",
        "tentop4_bxw", "tentop5b_bxw", "esb_roofdet01_dc9", "cityhalldet0",
        "coop_projektwall3", "nj04e_bbwall01", "nj04e_brdgwall03", "wallbed_1b_mh8",
        "wallbed_2b_mh8", "wallbed_3b_mh8", "27_land01_lmap", "cc2_3_crprk_cst",
        "cityhall_gnd01_ns2", "cityhall_gnd02_ns2", "dm_prj_grnd04_mh7", "dm_un_hedge05_mh7",
        "gm-19_03", "mun_gnd01_mh2", "sp_weeds_mh10", "stmys_path2",
        "qw_astprkgrs5", "qw_astprkgrs7", "jers_tun01_mh3", "qw2_queenstun",
        "nj5_priswaste03", "nj5_priswaste04", "nj5_priswaste05", "nj5priscage00",
        "pris_baskbl2", "prispath_0", "bayrd_2_bxe", "baywindowsd_tf8",
        "weedbay05a", "et_piera", "et_pierb", "et_pierc",
        "et_pierd", "et_piere", "et_pierf", "et_pierg",
        "et_pierh", "njdockgrd01", "njdockgrd02", "njdockgrd04",
        "am_ap_runwayg", "am_ap_runwayh", "am_h02_freeway", "nj03hiway00",
        "nj03hiway03", "ag_roads_brks02", "ag_roads_brks03", "ag_roads_brks07",
        "tg_f_road1", "qw_road2", "qw_road3", "qw_road4",
        "bxe_road_14", "bxe_road_27", "bxe_road_39", "bxe_road_43",
        "bxe_road_57a", "bxe_road_63", "bxw_road_47", "bx_ind6_jetty03_road",
        "bxbayroad_1", "croad", "10_road2_mh1", "10_road3_mh1",
        "10_road_mh1", "21_road02_mh1", "newjunt_mh10", "newroads_11_mh3",
        "newroads_12_mh3", "newroads_13_mh3", "newroads_16_mh3", "newroads_23_mh3",
        "newroads_26_mh3", "newroads_32_mh3", "newroads_41_mh3", "newroads_41b_mh3",
        "newroads_44_mh3", "road1_02_mh1", "road11_01_mh1", "road14_01_mh1",
        "road2_01_mh1", "road22_01_mh1", "road_02_mh2", "road_03_mh2",
        "road_06b_mh2", "road_08_mh10", "road_10_mh2", "road_11_mh2",
        "road_12_mh04", "road_17_mh5", "road_20_mh04", "road_25_mh2",
        "road_26_mh10", "road_26b_mh10", "road_28_mh04", "road_28_mh2",
        "road_28_mtf8", "road_29_mh04", "road_30_mh2", "road_31_mh04",
        "road_31_mh2", "road_31_mtf8", "road_32_mh04", "road_33_mh04",
        "road_33b_mh04", "road_34_mh2", "road_36_mh2", "road_37_mh2",
        "road_37_mh5", "road_40_mh5", "road_49_mh5", "road_55_mh5",
        "road_56_mtf8", "road_59_mh7", "cppave09_mh8", "smordmanh03_mxr15",
        "ts_roads04_dc9", "ts_roads27_dc9", "newj4e_road07", "newj4e_road15",
        "nj01_08road", "nj01_24road", "nj01_31road", "nj02road_02",
        "nj03hiway08", "nj03hiway09", "nj03road05", "nj03road06",
        "nj03road12", "nj03road16", "nj03road32", "nj03road33",
        "nj03road51", "embankment1d_mh8", "embankment2d_mh8", "embankment4d_mh8",
        "embankment5d_mh8", "gas_terr_mh2", "soho02_terrain_mh2", "04_terr01_mh2",
        "mh2_08_ter01_mh2", "mh2_08_ter05_mh2", "mh2_13_terr01_mh2", "mh2_07_terrain_mh2",
        "mh2_10_terrain_mh2", "blk34_terrb_mh8", "nj01_13_gutter", "nj01_19_gutter1",
        "nj01_19_gutter2", "nj01_20_gutter1", "nj01_20_gutter2", "nj01_25_gutter1",
        "nj01_25_gutter2", "nj01_26_gutter", "nj01_27_gutter", "nj01_32_gutter",
        "nj01_39_gutter", "nj01_40_gutter", "dm_roofpipe02_mh7", "mh3_07_pipes0",
        "tg_fway_pipes", "bxepink_grnd_bay2", "hp1_grnd", "nj5_bld4grnd",
        "sb2_grnd", "am_ap_carpk_gnd1", "am_ap_carpk_gnd2", "et_groundsouth",
        "ltrain_ground", "mp_ground01_mh3", "ng_ground_top", "nj04e_ground1",
        "nj04e_ground2", "nj04e_ground5", "nj04e_ground6", "nj04e_ground7",
        "nj04e_ground8", "og_bs3blk07ground", "og_bs3blk08ground", "tg_sh4_nground",
        "et_docketrance1", "wi1_dockbase", "wi1_docks", "base_wresd_mh4",
        "et_cranebase06", "et_cranebase07", "esb_basedet01_dc9", "esb_basedet02_dc9",
        "esb_basedet03_dc9", "esb_basedet04_dc9", "tg_cibase_01", "tg_cibase_02",
        "tg_cibase_03", "tg_cp3_projbase", "wi_wt_base7", "wi_wt_base8",
        "12_land01_mh5", "am_ap_carpkisland1", "am_ap_carpkisland2", "coop_projekt_land02",
        "coop_projekt_land03", "dmblandio", "ind1_upass_landb", "land_cc4",
        "nj04paulieland01", "nj04paulieland02", "nj05_land03b02", "pp_stairs01rail_mh12",
        "facetedtowerd_tf8", "lite_towerd_mh2", "lite_towerd_mh8", "northtowerd_mh8",
        "plaintowerd_tf8", "tower08d_mh8", "tower1d_mh4", "trumptowerd_mh4",
        "ts_atowerdet_dc9", "apt_corn_12_5d_ixx", "apt_corn1_10d_mh8", "aptmentsd_a2_mh4",
        "crnapt_uniacomd_mh4", "aprts_03d_mh4", "aprts_03d_mh4_lmap", "aprts_04d_mh4",
        "aprt_10_24d_mh4", "rdwrks_reelixr", "ts_roads03wrks_dc9", "ts_roads21wrks_dc9",
        "blk23_unique1d_mh4", "blk30_unique1d_mh4", "blk30_unique2d_mh4", "cablesnposts_mh12",
        "ks_cabled01", "ws_cc_cables02_mh7", "hk_block02det_mh3", "hotel1d_block11_mh8",
        "hotel2d_block11_mh4", "hotel3d_block11_mh4", "hotel3d_block11_mh8", "nj01roadblock01",
        "nj01roadblock03", "nj01roadblock05", "nj01roadblock39", "bilboard75corn_dc9",
        "nj01_bilboardframe", "ts_bilboard", "eeris_logo_bkn", "detail_0",
        "detail_1", "detail_resid61i_mh12", "lite_detail_mh8", "lite_detailb_mh8",
        "rope06_mh12", "rope07_mh12", "rope08_mh12", "rope09_mh12",
        "ap_carpark_stp_01", "ap_carpark_stp_02", "ap_carpark_stp_03", "mh3_07_barbers_det",
        "ts_wigwamdet_01_dc9", "nj03_rubfnce_01", "ccbarrier1_mh7", "wi1_lightpoles",
        "et_radiomast", "nj_plumdingr", "24_chimneys1_mh04", "nathistd_mh4",
        "plazad2_tf8", "shp_corner1d_12_mh05", "timewarnerd_mh4", "white_coma_mh4",
        "jumparea3_mh12", "win_1x2_dlxr", "nj04pauliebunt01", "fordham_alpha2",
        "sb5_alpha", "dm_un_flag01_mh7", "dm_un_flag02_mh7", "aprt_7_33d_mx07",
        "aprts_01d_mh4", "aprts_02d_mh4", "aprts_02d2_mh4", "aprt_10_42d_mh4",
        "aprt_10_44d_mh4", "aprt_10_44d_mh8", "blk23_unique2d_mh4", "shp_corner1d_12_mh4",
        "shp_corner2d_12_mh4", "shp_cornerd_12a_mh4", "resi_builds9d_mh4", "tg_ciproj_balconyg",
        "cipblk2_ks2_00", "cipblk2_ks2_01", "cipblk_ks2_02", "04_03_dtl1_mh5",
        "08_bld01dtl_mh5", "08_bld02dtl_mh5", "08_bld03dtl_mh5", "08_bld04dtl_mh5",
        "08_bld05dtl2_mh5", "10_01_dtl1_mh5", "10_02_dtl1_mh5", "10_03_dtl1_mh5",
        "10_04_dtl1_mh5", "10_05_dtl1_mh5", "12_warehs01dtl_mh5", "13_blds1_dtl_mh5",
        "13_blds4_dtl_mh5", "13_blds6_dtl_mh5", "14_01_dtl1_mh5", "14_backdtls01_mh5",
        "15_blds1dtl1_mh5", "15_blds1dtl2_mh5", "15_blds1dtl3_mh5", "15_blds4dtl1_mh5",
        "15_blds4dtl2_mh5", "15_blds5dtl_mh5", "16_01_dtl1_mh5", "16_01_dtl2_mh5",
        "16_01_dtl3_mh5", "16_02_dtl1_mh5", "16_02_dtl2_mh5", "16_03_dtl1_mh5",
        "16_03_dtl2_mh5", "19_01_dtl1_mh5", "19_02_dtl1_mh5", "19_05_dtl1_mh5",
        "20_01_dtl1_mh5", "20_01_dtl2_mh5", "20_02_dtl1_mh5", "22_bld01dtl_mh5",
        "22_bld02dtl_mh5", "22_bld03dtl_mh5", "22_bld05dtl_mh5", "24_bld01dtl1_mh5",
        "24_bld01dtl2_mh5", "24_bld01dtl3_mh5", "26_02_dtl2_mh5", "26_03_dtl1_mh5",
        "26_04_dtl1_mh5", "26_05_dtl1_mh5", "b12_bld01dtl_mh5", "b12_meatfdtl_mh5",
        "b12_warhs02dtl_mh5", "brownstdtl01_mh5", "policehqdtl_mh10", "taino_dtl01_mh5",
        "taino_dtl02_mh5", "metbanns_mh06", "mus_skylightmh06", "nj03ac13veg",
        "nj03ac2041", "nj03ac2312", "nj03ac23alph3", "nj03ac24plnts",
        "nj03ac2912alph", "nj03ac2916", "nj03ac3208", "nj03ac3442grs",
        "nj03ac36alph", "nj04e_cstglue", "nj04e_glue01", "nj04e_glue02",
        "nj04e_glue05", "nj04e_glue06", "nj04e_glue07", "nj04e_glue09",
        "nj04e_glue10", "nj04e_glue11", "nj04e_glue12", "nj04e_glue69",
        "nj04e_indbuild02", "nj04e_indbuild33", "nj04e_indbuild35", "nj04e_indbuild36",
        "nj04e_indbuild38", "nj04eleaf_pile03", "nj04paulieweed01", "xnj2_cd30_01alley",
        "14_alley_mh1", "bxwsb8_alley", "nj_alley1", "swn04_blokalley",
        "ag_bushytree11", "ag_bushytree4", "ag_bushytree5", "ag_bushytree6",
        "ag_bushytree7", "bknbush_02", "et_bushlib02", "tr_dstore_det01_dc9",
        "ts_bawsaqdet_02_dc9", "ts_bilb8x14_dc9", "ts_bilbixrtile01_dc9", "ts_bilbstand1_dc9",
        "ts_bilcorn01_dc9", "ts_floodlitixr_dc9", "ts_floodlitixr2_dc9", "ts_floodlitixr3_dc9",
        "ts_roads03x_dc9", "ts_roads07_dc9", "ts_roads08_dc9", "ts_roads09x_dc9",
        "ts_roads12_dc9", "ts_roads14_dc9", "ts_roads15_dc9", "ts_roads18_dc9",
        "ts_roads19_dc9", "ts_roads21_dc9", "ts_roads22_dc9", "ts_roads23_dc9",
        "ts_roads29_dc9", "ts_roads31_dc9", "ts_roads32_dc9", "ts_roads58_dc9",
        "ts_roads60_dc9", "ts_rtheat1_det_dc9", "intbild1_d_mh12", "intbild2_d_mh12",
        "rez_bild8_33d_ix06", "bxw_coastfortwds", "bxw_constalpha", "sb4b_alpha",
        "sb6_glues", "sb7_alpha", "sb8_wires", "sbx4_weeds",
        "percyshpsd_mh8", "bc_clam_alpha", "bxwmanny_alpha", "hp_2_plants_alpha03",
        "hp1_alpha", "nj01_casino_alpha", "plant_weeds_bxe_e02", "plant_weeds_bxe_e03",
        "bkn_wi3_sigs2", "dmb_brokerd_bkn", "dmb_midg02_bkn", "hunts_p03_market",
        "03_waredet", "bm_aerial", "road_13_mh7", "bxe_road_40",
        "bxe_road_54", "bxe_road_66", "bxe_road_81", "beacon1_mh8",
        "beacon2_mh8", "bears_lbayalfa", "hk_slumber01det_mh3", "nj05_bridge_ivy",
        "nj05_ivy_test", "nj05_plntgngat01", "pave_treehole4a_mxr", "brown_accomd_mh4",
        "cc1_gardn_01a", "b4_gcdet02_mh7", "blk02_05det_mh10", "blk07_03det_mh10",
        "blk10_01det_mh10", "blk10_06det_mh10", "road_qe_21", "agld04_03",
        "municipal_det17_mh2", "tg_cimidrf", "qm_fh_hedge", "et_firestation01",
        "gastation1d_mh8", "cop_det01_mh2", "coptrain_det", "coop_police_shops2",
        "qw_nwcost", "qw2_lic7", "bigfish_d_mh10", "gm_16_09",
        "gm_16_24", "gm-08_07", "gm-19_09wire02", "nj5_gm12_ivy",
        "qw_drainpip", "newj_indbuild43", "newsky_det_mh7", "nj5_plat1_hid",
        "nj5derlct04b", "nj5sport", "dm_hoteldet02_mh7", "dm_hoteldet12_mh7",
        "hospitald1_mh8", "ld03_glue", "dm_un_cordn_mh7", "ld04_11",
        "dm_un_det02_mh7", "blck02_det010_mh7", "blck02_det01_mh7", "blck02_det02_mh7",
        "blck11_det02_mh7", "blck12_det05_mh7", "chrydet03_mh7", "dm_hotel_det11",
        "sp_tudor_03det_mh7", "sp_tudor_07det_mh7", "mh7_1det02_mh7", "dm_wooddet02_mh7",
        "dm_wooddet03_mh7", "hk_rdcrntn01det_mh3",
    };
    if (contains_any(kMisc)) return true;
  }

  if (mode >= 3) {
    static constexpr std::string_view kRoads[] = {"road", "coast", "det"};
    if (contains_any(kRoads)) return true;
  }

  return false;
}

inline uint32_t ApplyExtraDynamicShadowFlags(uint32_t flags, std::string_view model_name, int mode) {
  if ((flags & kModelFlagNoShadow) == 0) return flags;
  if (!MatchesExtraDynamicShadowModel(model_name, mode)) return flags;
  return flags & ~kModelFlagClearShadowMask;
}

}  // namespace recomp::gen
