// Map coordinates and public corridors from the approved Stunt Island atlas.
constexpr Placement venues[] {
    {"01", {412,793}},
    {"02", {279,728}},
    {"03", {731,737}},
    {"04", {1151,637}},
    {"05", {267,415}},
    {"06", {715,855}},
    {"07", {331,124}},
    {"08", {1363,602}},
    {"09", {777,297}},
    {"10", {1149,477}},
    {"11", {510,222}},
    {"12", {1284,670}},
    {"13", {1051,380}},
    {"14", {1356,734}},
    {"15", {1228,209}},
    {"16", {489,618}},
    {"17", {1341,322}},
    {"18", {685,213}},
    {"19", {1385,845}},
    {"20", {593,555}},
    {"21", {424,344}},
    {"22", {897,478}},
    {"23", {507,845}},
    {"A", {198,525}},
    {"B", {644,648}},
    {"C", {438,158}},
    {"D", {609,429}},
};
constexpr Hub hubs[] {
    {"rail-start",to_atlas(train_course.start)}, {"rail-crossing",to_atlas(train_course.finish)},
    {"runway-start",to_atlas(jet_course.start)}, {"runway-end",to_atlas(jet_course.finish)},
    {"sound-west",{332,797}}, {"sound-east",{445,820}},
    {"gull-west",{604,849}}, {"gull-east",{649,856}}, {"gull-point",{626,839}},
    {"bluff-south",{654,397}}, {"bluff-north",{705,372}}, {"lake-bluff",{678,383}},
    {"pass-east",{604,209}}, {"pass-west",{565,215}}, {"pass-view",{574,192}},
    {"cinder-west",{1175,235}}, {"cinder-east",{1266,218}},
    {"garage", {160,805}}, {"sound-docks",{162,854}}, {"bay-docks",{1338,794}}, {"airport",{459,872}},
    {"quay", {205,782}},
    {"farbank", {305,790}},
    {"delta", {379,701}},
    {"headland", {577,849}},
    {"northford", {515,484}},
    {"weir", {608,451}},
    {"saddle", {622,222}},
    {"basalt", {1027,279}},
    {"gorge", {1043,546}},
    {"orchards", {876,715}},
    {"interchange", {1196,683}},
    {"port", {1338,773}},
    {"quay-circle",{160,800}}, {"lake-house",{662,408}}, {"orchard-house",{860,727}},
};
void regional_roads(auto&& road) {
    road("garage","quay",parkway,{{174,799}, {188,790}});
    road("garage","sound-docks",access_road,{{158,816},{159,836},{162,846}});
    road("port","bay-docks",access_road,{{1338,784}});
    road("sound-east","airport",access_road,{{447,827},{449,840},{449,848},{459,862}});
    road("airport","runway-start",access_road,{{453,872},{443,872},{439,874}});
    road("runway-start","runway-end",access_road,{});
    road("runway-end","airport",access_road,{{480,876},{481,871},{475,870},{465,870}});
    road("quay","farbank",bridge,{{211,786}, {216,787}, {235,785}, {259,789}, {279,792}});
    road("farbank","sound-west",parkway,{});
    road("sound-west","01",parkway,{{340,792},{356,798}});
    road("02","quay",tunnel,{{244,741}, {228,754}, {220,770}});
    road("02","delta",parkway,{{317,715}, {352,714}, {372,706}});
    road("delta","01",parkway,{{385,709},{387,728}, {387,747}});
    road("01","sound-east",parkway,{});
    road("sound-east","23",parkway,{{463,828}});
    // Through traffic follows the south shore while Easy Ride uses its original grid.
    road("sound-west","sound-east",parkway,{{339,803},{357,802},{374,810},{397,813},{418,819}});
    road("23","headland",parkway,{{532,853}, {550,856}});
    road("headland","gull-west",parkway,{});
    road("gull-west","gull-east",parkway,{{620,853}});
    road("gull-east","06",parkway,{});
    road("gull-west","gull-point",parkway,{{606,843},{612,842},{617,843}});
    road("gull-point","gull-east",parkway,{{632,840},{641,844},{650,848}});
    road("headland","03",parkway,{{585,822}, {625,803}, {667,806}, {681,781}});
    road("06","orchards",parkway,{{770,823}, {796,803}, {808,775}, {849,766}, {876,726}});
    road("03","rail-start",parkway,{{773,733},{793,721},{824,726}});
    road("rail-start","rail-crossing",parkway,{});
    road("rail-crossing","orchards",parkway,{{866,711}});
    road("delta","16",parkway,{{387,697},{389,678}, {422,665}, {433,634}});
    road("16","B",parkway,{{548,647}, {576,652}, {609,641}});
    road("B","03",parkway,{{663,684}, {681,685}, {693,704}});
    road("16","20",parkway,{{526,591}, {552,587}});
    // Stay east of the Up'n Down field until the turn into its trailhead.
    road("20","B",parkway,{{630,575}, {651,587}, {669,612}, {666,633}, {656,643}});
    road("20","northford",parkway,{{562,529}, {540,531}, {525,505}});
    road("northford","weir",parkway,{{537,470}, {558,469}, {581,454}});
    road("weir","D",parkway,{{618,441},{615,431}});
    road("D","bluff-south",parkway,{{614,423},{640,421}});
    road("bluff-south","bluff-north",parkway,{{661,394},{680,388},{700,378}});
    road("bluff-north","09",parkway,{{711,365},{712,349},{736,342}});
    road("bluff-south","lake-bluff",parkway,{{655,390},{665,385},{671,384}});
    road("lake-bluff","bluff-north",parkway,{{686,379},{695,376},{699,370}});
    road("09","18",tunnel,{{768,257}, {752,249}, {742,230}, {716,224}});
    road("18","saddle",parkway,{{662,218}, {646,225}});
    road("saddle","pass-east",parkway,{});
    road("pass-east","pass-west",parkway,{{596,212},{585,201},{580,209},{591,219},{571,226},{570,218}});
    road("pass-west","11",parkway,{});
    road("pass-east","pass-view",parkway,{{603,202},{591,195},{582,193}});
    road("pass-view","pass-west",parkway,{{568,194},{560,202},{564,208}});
    road("11","C",parkway,{{487,195}, {468,182}, {469,173}});
    road("C","07",parkway,{{407,150}, {391,151}, {381,142}});
    road("07","21",parkway,{{302,171}, {295,190}, {311,193}, {305,203}, {325,202}, {345,218}, {364,223}, {361,247}, {379,257}, {383,289}, {401,301}});
    road("11","21",parkway,{{495,263}, {474,278}, {475,298}, {459,318}});
    road("21","05",logging,{{385,348}, {365,368}, {370,379}, {349,390}, {321,390}});
    road("21","D",logging,{{464,360}, {498,377}, {531,378}, {546,392}, {558,403}, {580,411}});
    road("05","A",logging,{{242,456}, {218,467}, {221,486}, {203,496}, {205,523}});
    road("A","delta",logging,{{217,550}, {244,563}, {261,577}, {287,588}, {300,608}, {322,618}, {337,653}, {356,666}, {374,691}});
    road("05","northford",parkway,{{311,430}, {343,442}, {374,437}, {409,457}, {433,457}, {461,476}, {488,478}});
    road("09","basalt",parkway,{{822,301}, {854,290}, {875,296}, {897,289}, {920,268}, {943,253}, {963,261}, {989,258}});
    road("basalt","cinder-west",parkway,{{1062,265}, {1084,250}, {1107,246}, {1124,236}, {1152,245}});
    road("cinder-west","15",parkway,{});
    road("15","cinder-east",parkway,{});
    road("cinder-west","cinder-east",parkway,{{1180,242},{1193,236},{1213,232},{1239,228},{1253,222}});
    road("cinder-east","17",parkway,{{1284,221}, {1320,231}, {1344,245}, {1330,255}, {1345,269}, {1333,285}});
    road("17","13",parkway,{{1302,342}, {1268,348}, {1254,361}, {1222,353}, {1191,369}, {1158,362}, {1127,378}});
    road("basalt","13",parkway,{{1035,303}, {1019,320}, {1024,339}});
    road("13","22",parkway,{{1003,383}, {983,399}, {990,411}, {968,430}, {950,431}, {935,449}});
    road("22","weir",parkway,{{851,479}, {819,471}, {804,483}, {786,474}, {759,482}, {735,466}, {701,471}, {679,454}, {647,458}});
    road("13","10",parkway,{{1091,408}, {1116,417}, {1102,429}, {1116,436}});
    // Descend on the east bank. The viaduct is the only river crossing.
    road("10","gorge",parkway,{{1119,495},{1107,503},{1093,504},{1087,509},{1082,514},
        {1074,517},{1067,520},{1061,525},{1057,531},{1055,537},{1050,542}});
    // The west bank wraps around a sandstone spur before the falls open up.
    road("gorge","orchards",viaduct,{{1030,561},{1032,566},{1031,570},{1026,573},
        {1020,574},{1015,572},{1009,570},{1003,573},{1001,579},{999,585},{995,593},
        {988,596},{980,599},{976,606},{978,615},{972,632},{978,649},{954,670},
        {936,666},{923,688},{906,689},{879,706}});
    road("10","04",parkway,{{1185,505}, {1183,531}, {1169,547}, {1181,565}, {1164,584}, {1174,595}});
    road("orchards","interchange",parkway,{{887,716},{911,735}, {951,732}, {986,750}, {1016,747}, {1040,726}, {1070,725}, {1098,711}, {1126,713}, {1158,691},{1188,688}});
    road("04","interchange",highway,{{1175,665},{1189,678}});
    road("04","08",highway,{{1199,640}, {1225,635}, {1247,615}, {1272,614}, {1307,599}});
    road("08","12",highway,{{1365,638}, {1345,651}, {1328,650}});
    road("interchange","12",highway,{{1201,673},{1224,684}, {1236,671}});
    road("12","14",highway,{{1318,692}, {1318,706}, {1334,715}});
    road("14","19",highway,{{1391,758}, {1412,769}, {1416,791}, {1402,806}});
    road("19","port",highway,{{1358,817}, {1358,801}, {1346,776}});
    road("port","14",highway,{{1336,763},{1343,756}});
    road("interchange","port",highway,{{1203,689},{1215,697}, {1248,704}, {1268,715}, {1294,731}, {1315,756},{1330,772}});
    // Append spurs to keep the scenery seeds along existing roads stable.
    road("garage","quay-circle",access_road,{});
    road("bluff-south","lake-house",access_road,{{657,405},{664,405}});
    road("orchards","orchard-house",access_road,{{868,721},{865,727}});
}
