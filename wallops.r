data 'MENU' (128) {
	$"0080 0000 0000 0000 0000 FFFF FFFB 0114"            /* .Ä.............. */
	$"1041 626F 7574 2057 616C 6C6F 7073 2E2E"            /* .About Wallops.. */
	$"2E00 0000 0001 2D00 0000 0000"                      /* ......-..... */
};

data 'MENU' (129) {
	$"0081 0000 0000 0000 0000 FFFF FFF7 0446"            /* .Å.............F */
	$"696C 650A 436F 6E6E 6563 742E 2E2E 004E"            /* ile.Connect....N */
	$"0000 0B53 6574 7469 6E67 732E 2E2E 0000"            /* ...Settings..... */
	$"0000 012D 0000 0000 0451 7569 7400 5100"            /* ...-.....Quit.Q. */
	$"0000"                                               /* .. */
};

data 'MENU' (130) {
	$"0082 0000 0000 0000 0000 FFFF FFFF 0445"            /* .Ç.............E */
	$"6469 7403 4375 7400 5800 0004 436F 7079"            /* dit.Cut.X...Copy */
	$"0043 0000 0550 6173 7465 0056 0000 00"              /* .C...Paste.V... */
};

data 'MENU' (131) {
	$"0083 0000 0000 0000 0000 FFFF FFFF 0456"            /* .É.............V */
	$"6965 770C 5072 6576 696F 7573 2054 6162"            /* iew.Previous Tab */
	$"002C 0000 084E 6578 7420 5461 6200 2E00"            /* .,...Next Tab... */
	$"0009 436C 6F73 6520 5461 6200 5700 0006"            /* .∆Close Tab.W... */
	$"4967 6E6F 7265 001B 8400 00"                        /* Ignore..Ñ.. */
};

data 'MENU' (132) {
	$"0084 0000 0000 0000 0000 FFFF FFFF 0649"            /* .Ñ.............I */
	$"676E 6F72 6505 4A6F 696E 7300 0000 000B"            /* gnore.Joins..... */
	$"5061 7274 732F 5175 6974 7300 0000 000C"            /* Parts/Quits..... */
	$"4E69 636B 2043 6861 6E67 6573 0000 0000"            /* Nick Changes.... */
	$"00"                                                 /* . */
};

data 'MENU' (133) {
	$"0085 0000 0000 0000 0000 FFFF FFFB 0657"            /* .Ö.............W */
	$"696E 646F 770C 4869 6465 2057 696E 646F"            /* indow.Hide Windo */
	$"7773 0048 0000 012D 0000 0000 00"                   /* ws.H...-..... */
};

data 'MBAR' (128) {
	$"0005 0080 0081 0082 0083 0085"                      /* ...Ä.Å.Ç.É.Ö */
};

data 'ALRT' (128) {
	$"0080 0080 00CA 0174 0080 5555 300A"                 /* .Ä.Ä. .t.ÄUU0. */
};

data 'DITL' (128) {
	$"0001 0000 0000 002E 00AD 0042 00E7 0402"            /* .........≠.B.... */
	$"4F4B 0000 0000 0009 004E 002B 00EA 0802"            /* OK.....∆.N.+.... */
	$"5E30"                                               /* ^0 */
};

data 'DITL' (129, "CONNECT_DITL") {
	$"0010 0000 0000 00D7 0096 00EB 00E0 0407"            /* .......◊.ñ...... */
	$"436F 6E6E 6563 7400 0000 0000 000A 0096"            /* Connect........ñ */
	$"001A 0144 1000 0000 0000 0023 0096 0033"            /* ...D.......#.ñ.3 */
	$"00CA 1004 3636 3637 0000 0000 003C 0096"            /* . ..6667.....<.ñ */
	$"004C 00F4 1000 0000 0000 0055 0096 0065"            /* .L.........U.ñ.e */
	$"00F4 1000 0000 0000 006E 0096 007E 00F4"            /* .........n.ñ.~.. */
	$"1000 0000 0000 0087 0096 0097 0144 1000"            /* .......á.ñ.ó.D.. */
	$"0000 0000 00A0 0096 00B2 00B4 0500 0000"            /* .....†.ñ.≤.¥.... */
	$"0000 00B9 0096 00C9 0144 1000 0000 0000"            /* ...π.ñ.….D...... */
	$"000A 000A 001A 0055 8807 5365 7276 6572"            /* .......Uà.Server */
	$"3A72 0000 0000 0023 000A 0033 005E 880C"            /* :r.....#...3.^à. */
	$"5365 7276 6572 2050 6F72 743A 0000 0000"            /* Server Port:.... */
	$"003C 000A 004C 0089 8810 5365 7276 6572"            /* .<...L.âà.Server */
	$"2050 6173 7377 6F72 643A 0000 0000 0055"            /*  Password:.....U */
	$"000A 0065 0055 8805 4E69 636B 3A3A 0000"            /* ...e.Uà.Nick::.. */
	$"0000 006E 000A 007E 0055 8806 4964 656E"            /* ...n...~.Uà.Iden */
	$"743A 0000 0000 0087 000A 0097 0055 880A"            /* t:.....á...ó.Uà. */
	$"5265 616C 204E 616D 653A 0000 0000 00A0"            /* Real Name:.....† */
	$"000A 00B0 0055 880A 4869 6465 204D 4F54"            /* ...∞.Uà.Hide MOT */
	$"443A 0000 0000 00B9 000A 00CA 0072 880D"            /* D:.....π... .rà¬ */
	$"4A6F 696E 2043 6861 6E6E 656C 3A6E"                 /* Join Channel:n */
};

data 'DITL' (130, "ABOUT_DITL", purgeable, preload) {
	$"0002 0000 0000 00B4 0140 00C8 017C 0402"            /* .......¥.@.».|.. */
	$"4F4B 0000 0000 000A 00DC 0090 01A2 880E"            /* OK.........ê.¢à. */
	$"5E30 0D0D 5E31 0D0D 5E32 0D0D 5E33 0000"            /* ^0¬¬^1¬¬^2¬¬^3.. */
	$"0000 0000 FFD8 0106 011E C002 C180"                 /* .....ÿ....¿.¡Ä */
};

data 'DITL' (131, "SETTINGS_DITL") {
	$"0006 0000 0000 005A 00BF 006E 0109 0404"            /* .......Z.ø.n.∆.. */
	$"5361 7665 0000 0000 000A 00BE 001A 01BE"            /* Save.......æ...æ */
	$"1000 0000 0000 0023 00BE 0033 01BE 1000"            /* .......#.æ.3.æ.. */
	$"0000 0000 003C 00BE 004C 01BE 1000 0000"            /* .....<.æ.L.æ.... */
	$"0000 000A 000A 001A 009F 8813 5075 7368"            /* .........üà.Push */
	$"6F76 6572 2041 5049 2054 6F6B 656E 3A12"            /* over API Token:. */
	$"0000 0000 0023 000A 0034 0096 8812 5075"            /* .....#...4.ñà.Pu */
	$"7368 6F76 6572 2055 7365 7220 4B65 793A"            /* shover User Key: */
	$"0000 0000 003C 000A 004D 00B2 8817 4F74"            /* .....<...M.≤à.Ot */
	$"6865 7220 5075 7368 6F76 6572 204F 7074"            /* her Pushover Opt */
	$"696F 6E73 3A00"                                     /* ions:. */
};

data 'DLOG' (129, "SETTINGS_DLOG") {
	$"006A 000E 00DE 01DA 0004 0000 0100 0000"            /* .j.............. */
	$"0000 0083 0853 6574 7469 6E67 73"                   /* ...É.Settings */
};

data 'DLOG' (130, "ABOUT") {
	$"0032 0024 0120 01CB 0001 0000 0000 0000"            /* .2.$. .À........ */
	$"0000 0082 0000 280A"                                /* ...Ç..(. */
};

data 'DLOG' (128, "CONNECT_DLOG") {
	$"0034 0056 0128 01AA 0004 0000 0100 0000"            /* .4.V.(.™........ */
	$"0000 0081 1143 6F6E 6E65 6374 2074 6F20"            /* ...Å.Connect to  */
	$"5365 7276 6572"                                     /* Server */
};

data 'vers' (1) {
	$"0220 8000 0000 0332 2E32 2B32 2E32 20A9"            /* . Ä....2.2+2.2 © */
	$"2032 3032 322D 3230 3236 2C20 6A6F 7368"            /*  2022-2026, josh */
	$"7561 2073 7465 696E 203C 6A63 7340 6A63"            /* ua stein <jcs@jc */
	$"732E 6F72 673E"                                     /* s.org> */
};

data 'ICN#' (128) {
	$"0000 0000 0000 0000 FFFF FFFE A000 0003"            /* ............†... */
	$"FFFF FFFF 8000 0103 B9D6 E173 8000 0103"            /* ....Ä...π÷.sÄ... */
	$"BDF7 C17B 8000 0103 B9E0 0173 8000 0103"            /* Ω.¡{Ä...π..sÄ... */
	$"B9BB E173 8000 0103 BDEF 8163 8000 0103"            /* πª.sÄ...Ω.ÅcÄ... */
	$"B1DE 017B 8000 0103 BDF6 0103 8000 0103"            /* ±..{Ä...Ω...Ä... */
	$"BDC0 0103 8000 0103 8000 0103 8000 0103"            /* Ω¿..Ä...Ä...Ä... */
	$"FFFF FFFF 8000 0003 8000 0003 FFFF FFFF"            /* ....Ä...Ä....... */
	$"7FFF FFFF 0000 0000 0000 0000 0000 0000"            /* ................ */
	$"0000 0000 0000 0000 FFFF FFFE FFFF FFFF"            /* ................ */
	$"FFFF FFFF FFFF FFFF FFFF FFFF FFFF FFFF"            /* ................ */
	$"FFFF FFFF FFFF FFFF FFFF FFFF FFFF FFFF"            /* ................ */
	$"FFFF FFFF FFFF FFFF FFFF FFFF FFFF FFFF"            /* ................ */
	$"FFFF FFFF FFFF FFFF FFFF FFFF FFFF FFFF"            /* ................ */
	$"FFFF FFFF FFFF FFFF FFFF FFFF FFFF FFFF"            /* ................ */
	$"FFFF FFFF FFFF FFFF FFFF FFFF FFFF FFFF"            /* ................ */
	$"7FFF FFFF 0000 0000 0000 0000 0000 0000"            /* ................ */
};

data 'BNDL' (128) {
	$"574C 4F50 0000 0001 4652 4546 0000 0000"            /* WLOP....FREF.... */
	$"0080 4943 4E23 0000 0000 0080"                      /* .ÄICN#.....Ä */
};

data 'FREF' (128) {
	$"4150 504C 0000 00"                                  /* APPL... */
};

data 'SICN' (128, "NOTIFICATION_ICON") {
	$"0000 0000 4924 4AA4 4BA4 6AA4 5AB6 0000"            /* ....I$J§K§j§Z∂.. */
	$"0000 1334 2AA4 2AB4 2B10 1234 0000 0000"            /* ...4*§*¥+..4.... */
};

data 'WLOP' (0, "Owner resource") {
	$"00"                                                 /* . */
};

data 'PICT' (-16000) {
	$"1994 0007 0007 010D 014D 1101 A000 8201"            /* .î.....¬.M..†.Ç. */
	$"000A 0007 0007 010D 014D 9800 2800 0000"            /* .......¬.Mò.(... */
	$"0001 0001 4000 0000 0001 0001 4000 0A00"            /* ....@.......@... */
	$"0A01 0A01 4A00 0102 D900 02D9 0002 D900"            /* ....J........... */
	$"02D9 0002 D900 02D9 0002 D900 02D9 0002"            /* ................ */
	$"D900 02D9 0002 D900 02D9 0002 D900 02D9"            /* ................ */
	$"0002 D900 02D9 0002 D900 06EC 0000 28EF"            /* ..............(. */
	$"0006 EC00 0086 EF00 07EC 0001 52C0 F000"            /* .....Ü......R¿.. */
	$"08ED 0002 0495 50F0 000B F000 050A AA00"            /* .....ïP.......™. */
	$"0449 5CF0 000D F200 0715 6AF5 5542 8924"            /* .I\..¬....j.UBâ$ */
	$"B6F0 000B F200 FD55 037A A092 ABF0 000E"            /* ∂......U.z†í´... */
	$"F300 0805 2AAA ADAA 954A 2957 F000 0FF3"            /* ....*™≠™ïJ)W.... */
	$"0000 02FE AA05 DDEB 5124 A9C0 F100 0FF3"            /* ....™...Q$©¿.... */
	$"0009 152A AAAD AB5B 585B 5780 F100 0FF3"            /* .∆.*™≠´[X[WÄ.... */
	$"0009 55AA AAB6 BFAB AF55 D5E0 F100 0FF3"            /* .∆U™™∂ø´ØU’..... */
	$"0009 9555 6EDD DFDD 75BD 57A0 F100 10F4"            /* .∆ïUn...uΩW†.... */
	$"000A 0254 5B7B 6FFF F5BE BFAB 40F1 0011"            /* ...T[{o..æø´@... */
	$"F400 0B15 A556 EDBF FFEE FBFB BEAC 18F2"            /* ....•V.ø....æ¨.. */
	$"0011 F400 0B12 B54A BFD5 EFFE DADF FF85"            /* ......µJø’.....Ö */
	$"60F2 0011 F400 0B4D 88BB ECAF FFFF AFFA"            /* `......Màª.Ø..Ø. */
	$"BD57 40F2 0011 F400 0B4A A54A BFFA BFFF"            /* ΩW@......J•Jø.ø. */
	$"F55F DEB7 E0F2 0013 F600 0601 0A3A 4AD5"            /* ._.∑.........:J’ */
	$"7DD7 FEFF 03FA F55F A0F2 0013 F600 0D03"            /* }◊....._†.....¬. */
	$"215B 5A95 AEDD DFFF FEAF 5A6B F0F2 0013"            /* ![ZïÆ....ØZk.... */
	$"F600 0D08 49EA F6B2 EDB7 7FFF FDFB F5BF"            /* ..¬.I..≤.∑.....ø */
	$"DEF2 0013 F600 0D25 05BD DA8A AFD5 DFFF"            /* ......¬%.Ω.äØ’.. */
	$"FF5C FA57 FDF2 0014 F700 0E01 140A FF6E"            /* .\.W...........n */
	$"AD7A FF7F FFFE F7F5 BFFB F200 14F6 000E"            /* ≠z......ø....... */
	$"150B 5F76 D4AF 6AAF FFFF D6FD AFFF A0F3"            /* .._v‘ØjØ..÷.Ø.†. */
	$"0014 F700 0604 482E FFDB 6ADB FDFF 04B5"            /* ......H...j....µ */
	$"FD7F FFC0 F300 14F6 000E 282A FEFD BA5D"            /* ...¿......(*..∫] */
	$"AADF FFFF EDFF AFFE F4F3 0015 F700 0F52"            /* ™.....Ø........R */
	$"D0B6 FDBE C5B7 7FEF FFFF BAFE FFEF DBF3"            /* –∂.æ≈∑....∫..... */
	$"0015 F700 0F4B 40AB FFFF FABB AABF FFFF"            /* .....K@´...ª™ø.. */
	$"EBFF AFDF FDF3 0015 F700 0F05 21AF F7F5"            /* ..Ø.........!Ø.. */
	$"65DA FBEF FFFF F6FF FFBF FAF3 0015 F700"            /* e........ø...... */
	$"0F29 93FF FDFF 7AF7 5D5F 5FFF D57F F7BF"            /* .)ì...z.]__.’..ø */
	$"FFF3 0015 F700 0F2A 27FF FFEB 5BAD EAFF"            /* .......*'...[≠.. */
	$"EFFF EDDF FC7F ACF3 0016 F700 012B 2FFE"            /* ......¨......+/. */
	$"FF0B FEDF 6EFF EAFF F6FF F73F FFC0 F400"            /* ....n......?.¿.. */
	$"16F8 0001 014A FDFF 0BFB EBD3 FD55 7FEA"            /* .....J.....”.U.. */
	$"FFFA 7F5F 80F4 0014 F700 011A 3FFC FF09"            /* ..._Ä.......?..∆ */
	$"7DFF FB5F FEBF FF7F D6F0 F400 14F7 0000"            /* }.._.ø..÷....... */
	$"52FC FF0A DACF FF55 7FEB 5FFD 7FBB E0F4"            /* R....œ.U.._..ª.. */
	$"0012 F700 0028 FBFF 0853 FFD4 AFEB AFD7"            /* .....(...S.‘Ø.Ø◊ */
	$"7FBA F300 13F7 0000 45FC FF09 FB2F FF72"            /* .∫......E..∆./.r */
	$"BFED 5FFD FFD7 F300 15F8 0001 0123 FCFF"            /* ø._..◊.......#.. */
	$"0AFC AFFF DD2F F5E7 F77F DB40 F400 14F7"            /* ..Ø../.....@.... */
	$"0000 4FFC FF0A EA7F FFEA BFFA BBFF FFBE"            /* ..O.......ø.ª..æ */
	$"C0F4 0016 F800 0202 06BF FDFF 0AF1 2FFF"            /* ¿........ø..../. */
	$"FAAF EEEB FDBD 57F0 F400 14F7 0000 97FC"            /* .Ø...ΩW.......ó. */
	$"FF0A B0DF BFFA DFF7 6DFE F6BD E0F4 0016"            /* ..∞.ø...m..Ω.... */
	$"F700 100E FFF7 FFFF F5EA 5D8F FF77 F9DA"            /* ..........]è.w.. */
	$"7FBE B6F0 F400 16F7 0001 3AB7 FEFF 0BEF"            /* .æ∂.......:∑.... */
	$"A155 FF7A FFF7 EFBF D5EF E0F4 0016 F700"            /* °U.z...ø’....... */
	$"101B 7DF7 FFFF FBE8 57FF BFBF FF72 FFFD"            /* ..}.....W.øø.r.. */
	$"F6F8 F400 16F7 0010 5AEB F7FF FFDE 92AF"            /* ........Z.....íØ */
	$"FFFE EFFB DEAF FFBB E8F4 0017 F800 1102"            /* .....Ø.ª........ */
	$"55EB F7FF FFFB D45F BFDE F7FB 7DAF FFBB"            /* U.....‘_ø...}Ø.ª */
	$"F8F4 0015 F700 00A5 FDFF 0BD5 52BE 7F2D"            /* .......•...’Ræ.- */
	$"AFFF 7AFB FDEE D8F4 0015 F700 00B3 FDFF"            /* Ø.z...ÿ......≥.. */
	$"0BFB 59BE 2F87 F5FB BF5F FFEF FCF4 0016"            /* ..Yæ/á..ø_...... */
	$"F800 0102 4FFD FF0B F6EA 7E3E 8B5F FFF5"            /* ....O.....~>ã_.. */
	$"6FFF FDEC F400 16F8 0001 114F FDFF 0BF5"            /* o..........O.... */
	$"777E 2FC3 F5FF FFAB FF7E FCF4 0016 F800"            /* w~/√...´.~...... */
	$"0124 9FFD FF0B FAF7 7E3E C7FF FDFE DFFF"            /* .$ü.....~>«..... */
	$"EFFC F400 16F8 0001 029F FDFF 0BFE F77F"            /* .........ü...... */
	$"5F43 7EFF FF6B FF7E FEF4 0015 F800 0181"            /* _C~..k.~.......Å */
	$"5FFC FF0A FEBF FEC6 8FFF FEB6 FFDF FCF4"            /* _....ø.∆è..∂.... */
	$"0014 F800 0184 5FFB FF09 37FF 47EB FFFF"            /* .....Ñ_..∆7.G... */
	$"6D7F FFFF F400 15F8 0001 092F FCFF 0AFE"            /* m.........∆/.... */
	$"BDF5 CD57 FFFF ADFF DFFE F400 17F8 0002"            /* Ω.ÕW..≠......... */
	$"012F F7FD FF0B FB4F 5ECE 57FF FFD6 FFEB"            /* ./.....O^ŒW..÷.. */
	$"FF80 F500 16F8 0001 445F FCFF 0BFD 57EB"            /* .Ä......D_....W. */
	$"8D2F FFFF BD5F FFF9 80F5 0017 F800 0204"            /* ç/..Ω_..Ä....... */
	$"9FDF FDFF 0BFE A1BA 995F FFFF EF5F FFFC"            /* ü.....°∫ô_..._.. */
	$"C0F5 0018 F900 0201 027F FEFF 0C7F FFFA"            /* ¿............... */
	$"B5DF 656F FFFF D2FF D7FC F400 16F9 0002"            /* µ.eo..“.◊....... */
	$"0122 7FFC FF0A FEB4 ACB5 7FFF FFFE BFFF"            /* .".....¥¨µ....ø. */
	$"FEF4 0016 F800 0040 FDFF 05BF FFFE 9553"            /* .......@...ø..ïS */
	$"5FFE FF03 FBEF F7EC F400 14F9 0001 0200"            /* _............... */
	$"FAFF 0256 DAAB FEFF 03EA AFFF FEF4 0017"            /* ...V.´....Ø..... */
	$"F800 0001 FEFF 0DFE FFFF FEAA ADFE F7FF"            /* ......¬....™≠... */
	$"FFEE EFFF ECF4 0012 F800 0001 FAFF 01AB"            /* ...............´ */
	$"7DFD FF03 F5B3 FFFE F400 14F8 0000 13FB"            /* }....≥.......... */
	$"FF0A F575 F7FE DFFF FFED BFFE F4F4 0014"            /* ...u......ø..... */
	$"F900 0102 50FA FF09 9AB6 EFEF FFEB F755"            /* ....P..∆ö∂.....U */
	$"FFFE F400 17F8 0000 2DFE FF05 FEFF FFFA"            /* ........-....... */
	$"EEF7 FEFF 04B5 FADB FF72 F400 17F8 0000"            /* .....µ...r...... */
	$"8DFE FF00 FEFE FF09 53F7 FD6F FFFD FADD"            /* ç......∆S..o.... */
	$"FFB8 F400 18F9 0001 0137 FEFF 0D7F FFFF"            /* .∏.......7..¬... */
	$"FADF BFFF FFBF F7BF 7B7F F0F4 0016 F800"            /* ..ø..ø.ø{....... */
	$"003A FDFF 0C7F FFFE A8FF FF6D BBFE CFFA"            /* .:......®..mª.œ. */
	$"FFBC F400 17F8 0000 D5FE FF00 BFFE FF09"            /* .º......’...ø..∆ */
	$"6F97 FBDF F6FF FFEB 7FE8 F400 18F9 0001"            /* oó.............. */
	$"044B FEFF 00DF FEFF 096A BDFF DD7E FDFF"            /* .K......∆jΩ..~.. */
	$"FEBF F8F4 0017 F800 0097 FEFF 0DDF BFFF"            /* .ø.......ó..¬.ø. */
	$"FFAB 6FDD B7F5 7FFF FEFF F8F4 0017 F800"            /* .´o.∑........... */
	$"004D FEFF 0DDF BFFF FFF5 A96D D57D BBFF"            /* .M..¬.ø...©m’}ª. */
	$"FF5F FCF4 0017 F800 0475 7FFF FFEF FEFF"            /* ._.......u...... */
	$"09F5 6F77 7FBB DAFF FFBF FCF4 0018 F900"            /* ∆.ow.ª...ø...... */
	$"0201 3D3F FEFF 00DF FEFF 0855 AFA5 EB5B"            /* ..=?.......UØ•.[ */
	$"FFFF AFFF F400 13F8 0000 ACF9 FF04 75BA"            /* ..Ø.......¨...u∫ */
	$"DD5E F7FE FF01 FE80 F500 18F9 0002 0176"            /* .^.....Ä.......v */
	$"3FFD FF0C FBFF FFBE BF76 F775 FFFF EFFF"            /* ?......æøv.u.... */
	$"C0F5 0018 F900 0201 50BF FDFF 00F7 FEFF"            /* ¿.......Pø...... */
	$"08FD F6AD DEEF FFEF FF80 F500 16F8 0001"            /* ...≠.....Ä...... */
	$"E49F FDFF 00FB FDFF 07FB EDFB 6BFF F7FF"            /* .ü..........k... */
	$"E0F5 0019 F900 0203 407F FEFF 01DF EFFE"            /* ........@....... */
	$"FF04 FDFF FBEB 57FE FF00 C0F5 0017 F900"            /* ......W...¿..... */
	$"0201 E51F FDFF 00F5 FDFF 07CF DD7B DFFF"            /* ...........œ.{.. */
	$"FDFF F0F5 0018 F900 0201 80BF FDFF 00FB"            /* ..........Äø.... */
	$"FEFF 08FE 7F56 DF7F FFFF 7FD8 F500 17F8"            /* .....V.....ÿ.... */
	$"0001 C03F FDFF 00ED FEFF 04FE DFF6 F3B7"            /* ..¿?...........∑ */
	$"FEFF 00F8 F500 19F9 0002 0185 7FFE FF01"            /* ...........Ö.... */
	$"DFBB FEFF 04FD FFDE AEF5 FEFF 00F8 F500"            /* .ª......Æ....... */
	$"15F8 0001 403F FDFF 00FA FCFF 06BF B57D"            /* ....@?.......øµ} */
	$"7FFF FFFE F500 16F9 0002 0205 7BFE FF00"            /* ............{... */
	$"DFFB FF06 FAAF 7FF7 FFF7 FBF5 0018 F900"            /* .....Ø.......... */
	$"0201 053F FEFF 0ADF FEFF FEBF FFDB F76B"            /* ...?.......ø...k */
	$"757D FEFF F500 17F8 0003 28B7 F77F FDFF"            /* u}........(∑.... */
	$"0AFD EBDF EFFF B57F D76F FF7F F500 1AF9"            /* ......µ.◊o...... */
	$"0002 0305 77FE FF00 DFFE FF0A 6D6B F7DF"            /* ....w.......mk.. */
	$"557F FB77 FFFF 80F6 001A F900 0204 09CB"            /* U..w..Ä.......∆À */
	$"FEFF 0EBF AFFF FEB6 92AF F95A ADBE AFFF"            /* ...øØ..∂íØ.Z≠æØ. */
	$"FF40 F600 1AF9 0014 0324 17DF FFFF DEAB"            /* .@.......$.....´ */
	$"FFFF AACA B3FD CAAA EBDB FFFF E0F6 001A"            /* ..™ ≥. ™........ */
	$"F900 0204 0A5F FEFF 0EDF F7FF FF77 24AD"            /* ....._.......w$≠ */
	$"AA35 57DE D7FF FFE0 F600 1AF9 0014 0222"            /* ™5W.◊.........." */
	$"4DBF FFFF BF9D FFFF D2B2 46D5 AA5A F7BB"            /* Mø..øù..“≤F’™Z.ª */
	$"FFFF F0F6 001A F900 020A 84EA FEFF 0EBE"            /* ..........Ñ....æ */
	$"F7BF FD6A 8AAA 7429 552D F7FF FFF0 F600"            /* .ø.jä™t)U-...... */
	$"1AF9 0014 0485 FA7F FFFF BE8D 702B AEA8"            /* .....Ö....æçp+Æ® */
	$"055B 4D0A B5BD FFFF FCF6 001A F900 020A"            /* .[M.µΩ.......... */
	$"09C1 FEFF 0EBF 6BA5 5D6B 4A92 2952 A557"            /* ∆¡...øk•]kJí)R•W */
	$"57FF F5F4 F600 1AF9 0002 0205 D0FE FF0E"            /* W...........–... */
	$"BFE9 7803 0AA2 494C 492A B5BA FFFD FEF6"            /* ø.x..¢ILI*µ∫.... */
	$"0019 F800 1323 D1BF FFFF BF9F A014 8555"            /* .....#—ø..øü†.ÖU */
	$"2493 A485 AFED 7FF5 3EF6 001A F800 142B"            /* $ì§ÖØ...>......+ */
	$"C4DF FFFF 7FC5 7504 8124 925A 1654 B6AB"            /* ƒ....≈u.Å$íZ.T∂´ */
	$"BFFF BF80 F700 1AF8 0014 0303 7FFF FF7A"            /* ø.øÄ...........z */
	$"57AC 1254 D249 22A1 22FB 7ADF FDBE 80F7"            /* W¨.T“I"°".z..æÄ. */
	$"001A F800 1445 A17F FFFF 5FFB FB01 1209"            /* .....E°..._....∆ */
	$"2495 54AA 3BDB 6FFF E7C0 F700 1AF8 0007"            /* $ïT™;.o..¿...... */
	$"4A26 DFFF FEFF FFAC FEA4 0991 4955 117A"            /* J&.....¨.§∆ëIU.z */
	$"AD6B 7FDB C0F7 001A F800 140A 82EF FEFD"            /* ≠k..¿.......Ç... */
	$"FFFF F712 5292 452A A955 1BEB AA95 7760"            /* ....RíE*©U..™ïw` */
	$"F700 1BF9 0004 1085 5BDF FEFE FF0D ADC9"            /* .......Ö[....¬≠… */
	$"28A9 128A A488 D57D 6AAB A9D0 F700 18F8"            /* (©.ä§à’}j´©–.... */
	$"0001 1749 FCFF 0DF5 7AAA 8948 A4B2 4A55"            /* ...I..¬.z™âH§≤JU */
	$"55AA 5ABF F8F7 001A F900 0302 0ED3 BFFD"            /* U™Zø.........”ø. */
	$"FF0D DEAD 2AA4 A255 4922 977A A497 B5D0"            /* .¬.≠*§¢UI"óz§óµ– */
	$"F700 19F9 0002 401F 17FC FF0D F76B A492"            /* ......@....¬.k§í */
	$"1213 6528 49FF 54A9 57FC F700 1BF9 0004"            /* ..e(I.T©W....... */
	$"08BF 7FFF FEFE FF02 AEB5 52FE 4907 5292"            /* .ø......ÆµR.I.Rí */
	$"B756 A117 BFDA F700 1BF9 0015 047F FA7D"            /* ∑V°.ø..........} */
	$"FF7F FFFF F5DD A925 2A45 5892 02BF 5555"            /* ......©%*EXí.øUU */
	$"AFFC F700 1BF9 0015 11FF FDFB FF7F FFFF"            /* Ø............... */
	$"DF6A A412 892A A425 557D 68B5 7F58 F700"            /* .j§.â*§%U}hµ.X.. */
	$"1CFA 0016 0213 FFFC 9DFF BFFF FFDF 5B55"            /* ........ù.ø...[U */
	$"4A65 4955 1249 3D75 2ABF F8F7 001A F900"            /* JeIU.I=u*ø...... */
	$"0325 FDF3 7BFD FF0D AAEC 8811 B882 5209"            /* .%..{..¬™.à.∏ÇR∆ */
	$"254E EA95 7AB0 F700 1BFA 0004 050B FEF3"            /* %N.ïz∞.......... */
	$"7BFD FF0D FBB6 A404 AD51 5940 94AF FAA5"            /* {..¬.∂§.≠QY@îØ.• */
	$"FFF0 F700 19F9 0002 53D7 8CFC FF0D D559"            /* ........S◊å..¬’Y */
	$"0002 7B4A 244A 425B F557 FD50 F700 1BFA"            /* ..{J$JB[.W.P.... */
	$"0004 0257 FFA1 F7FD FF0D FDD6 A001 5BD2"            /* ...W.°...¬.÷†.[“ */
	$"9502 294A FAAF EFE0 F700 1AFA 0003 052F"            /* ï.)J.Ø........./ */
	$"7F97 FCFF 0DFE A100 022E A948 014A 257E"            /* .ó..¬.°...©H.J%~ */
	$"FFFD 60F7 001A F900 029F FFDF FDFF 0EBE"            /* ..`......ü.....æ */
	$"AF7D 4002 AAED 254A 2295 BFFF FF60 F700"            /* Ø}@.™.%J"ïø..`.. */
	$"1BFA 0002 027F BFFD FF0B FDFF FBA0 8000"            /* ......ø......†Ä. */
	$"1554 9200 4849 FEFF 00C0 F700 16F9 0000"            /* .Tí.HI...¿...... */
	$"3FF9 FF0C FA50 000A EE49 0009 257F FFFD"            /* ?....P...I.∆%... */
	$"E0F7 001A FA00 0102 5FFC FF0F EFFF FFDC"            /* ........_....... */
	$"8800 515B A080 2491 7FFF FF80 F700 1CFA"            /* à.Q[†Ä$ë...Ä.... */
	$"0016 115E FFFF EFFF FFEF FFFD FEA0 0013"            /* ...^.........†.. */
	$"6DAA 0000 4A5F F8FF C0F7 0019 FA00 0105"            /* m™..J_..¿....... */
	$"3FFC FF0E DFFF F6AA 9481 49B7 6400 0281"            /* ?......™îÅI∑d..Å */
	$"6FF5 FFF6 0017 FA00 0101 C3FA FF0C FBB7"            /* o.........√....∑ */
	$"5088 4ADB F540 0025 157B FFF6 0018 F900"            /* PàJ..@.%.{...... */
	$"001F FCFF 0E7F FFAE FA00 0127 7FDA 1000"            /* .......Æ...'.... */
	$"00AF FFF4 F600 1AFA 0004 041C FFFF BFFD"            /* .Ø............ø. */
	$"FF0C EF5B 5001 1BBF FB50 0002 44FF B0F6"            /* ...[P..ø.P..D.∞. */
	$"0017 FA00 0101 73FA FF0C 7EE8 9128 ADFF"            /* ......s...~.ë(≠. */
	$"FE88 0001 137B 60F6 001A FA00 1411 29FF"            /* .à...{`.......). */
	$"FF7F FFFD FFFF 5FB6 C904 EFFF FFE5 0000"            /* ......_∂…....... */
	$"095F F500 1BFA 0004 05A7 FFFF 7FFE FF0D"            /* ∆_.......ß.....¬ */
	$"FDFA D910 133D FFFF B900 0852 6880 F600"            /* .....=..π..RhÄ.. */
	$"18F9 0002 90FF FEFD FF0C FEFB 55C9 12AF"            /* ....ê.......U….Ø */
	$"FFFF FE80 0009 0AF5 001D FA00 0301 0FFB"            /* ...Ä.∆.......... */
	$"FEFD FF0D F5DA DE52 A97F FFFF D554 0044"            /* ...¬...R©...’T.D */
	$"A880 F800 012A A921 0054 FA00 02A2 FB5E"            /* ®Ä...*©!.T...¢.^ */
	$"FCFF 04EF 7514 D5AF FEFF 0452 8812 B480"            /* ....u.’Ø...Rà.¥Ä */
	$"FC00 0015 FE55 0122 2425 024A 9244 FC00"            /* .....U."$%.JíD.. */
	$"021F 76BD FDFF 05F7 55AE EF09 7FFE FF03"            /* ..vΩ....UÆ.∆.... */
	$"ECA2 AB58 FE00 022A AAAA FD88 0195 5227"            /* .¢´X...*™™.à.ïR' */
	$"0A22 4952 AA40 0000 1082 EDBD FDFF 05FB"            /* ."IR™@...Ç.Ω.... */
	$"7EE8 B5AA 2FFE FF09 EF5A 8DED 2480 AAA2"            /* ~.µ™/..∆.Zç.$Ä™¢ */
	$"0888 FDAA 0152 4A28 0A95 2494 9112 A200"            /* .à.™.RJ(.ï$îë.¢. */
	$"002F D37B FDFF 05EE F75F AE12 BFFE FF0F"            /* ./”{....._Æ.ø... */
	$"F5A5 6AB2 4955 5515 5555 2444 4445 1555"            /* .•j≤IUU.UU$DDE.U */
	$"280A A4AA 5254 8812 0100 1FB7 7BFD FF05"            /* (.§™RTà....∑{... */
	$"FB7D 6AEA 928F FEFF 0FF6 ACAD AD25 554A"            /* .}j.íè....¨≠≠%UJ */
	$"A944 4495 5555 3552 AA28 0A52 47B9 2525"            /* ©DDïUU5R™(.RGπ%% */
	$"40A8 005E 5DF7 FDFF 05D7 F7DB 5D29 7FFE"            /* @®.^]....◊..]).. */
	$"FF0F EAA2 6AA2 5D5A B555 52AA 4A6A 55AA"            /* ...¢j¢]ZµUR™JjU™ */
	$"D555 2709 BF71 5490 A914 2290 255D FCFF"            /* ’U'∆øqTê©."ê%].. */
	$"05B5 F7EE D504 07FE FF0F FDAB 12A9 D24B"            /* .µ..’......´.©“K */
	$"5555 56AA B55A 955A AB5A 2709 52AF 9549"            /* UUV™µZïZ´Z'∆RØïI */
	$"14A2 944A 313B FCFF 059F DDBB 6C51 5FFE"            /* .¢îJ1;...ü.ªlQ_. */
	$"FF0F EA35 54AD 57AA DAAD A955 AAA5 5549"            /* ...5T≠W™.≠©U™•UI */
	$"5945 2709 BADA D454 A228 A528 54B7 FCFF"            /* YE'∆∫.‘T¢(•(T∑.. */
	$"0555 FFDD AA14 8BFE FF0F EDD5 52A2 A89B"            /* .U..™.ã....’R¢®õ */
	$"AEB6 EDAA ADBA DF6E D4BB 2809 CAB6 2B25"            /* Æ∂.™≠∫.n‘ª(∆ ∂+% */
	$"294A 4944 40AF FDFF 19FE DFFD B6F4 A555"            /* )JID@Ø......∂.•U */
	$"7FFF FFB6 B548 5AA5 44F6 D2AA AAEA D56A"            /* ...∂µHZ•D.“™™.’j */
	$"B2AA B527 09FD EBA5 A955 2925 2882 BFFC"            /* ≤™µ'∆..•©U)%(Çø. */
	$"FF05 EDFD BB54 104F FEFF 0FB5 AD65 4A90"            /* ....ªT.O...µ≠eJê */
	$"4215 5B6A F757 57AB 5EBB AD26 09A6 B4B5"            /* B.[j.WW´^ª≠&∆¶¥µ */
	$"556A 8ADD 4821 7FFB FF17 FEED B249 2AFF"            /* Ujä.H!......≤I*. */
	$"FFFE DD56 B229 5525 7DAD B529 6DB4 DBE5"            /* ...V≤)U%}≠µ)m¥.. */
	$"D4AA 2508 FAB5 AB55 BB52 5524 05FA FF17"            /* ‘™%..µ´UªRU$.... */
	$"BFBA DA04 8B7F FFFF 55D5 5AA6 A491 BF76"            /* ø∫..ã...U’Z¶§ëøv */
	$"AFBF 2ADE ED7F 7FDF 2508 AFAA BAAD 5495"            /* Øø*.....%.Ø™∫≠Tï */
	$"BA94 1BFA FF04 F975 3422 23FE FF0F FAB6"            /* ∫î.....u4"#....∂ */
	$"A55A DB6E DFDD FAE5 DF77 BBAA D575 2508"            /* •Z.n.....wª™’u%. */
	$"DAFB DAB7 D6D5 6CD1 4FFA FF17 FEDF 5A11"            /* ...∑÷’l—O.....Z. */
	$"117F FFFE B6AA B5A5 6C92 4FFE AEAE EBBA"            /* ....∂™µ•líO.ÆÆ.∫ */
	$"DD7E FF5F 2508 A75D 6BAD 7D37 D260 BFFA"            /* .~._%.ß]k≠}7“`ø. */
	$"FF17 F99C B90A 00AB FFFD 6B56 DADD B649"            /* ...úπ..´..kV..∂I */
	$"FFFB B7F5 BFFF B7AB B7D5 2508 F557 7EEA"            /* ..∑.ø.∑´∑’%..W~. */
	$"AD95 6ABA 50FA FF17 FECF 5D01 A80F FFFD"            /* ≠ïj∫P....œ].®... */
	$"B96A AB7F EB25 2FFF FABF FD75 FB7B BDFF"            /* πj´..%/..ø.u.{Ω. */
	$"260A BFEA D5BF 74AB 95D5 D57A 27FB FF16"            /* &.ø.’øt´ï’’z'... */
	$"DF2E 82B5 7FFF F5EA 155A DD54 A97F FFFF"            /* ..Çµ.....Z.T©... */
	$"EBBF BF6E DEEB 5A27 0AFA BEFD EBB7 55D7"            /* .øøn..Z'..æ..∑U◊ */
	$"7EF4 7FB9 FCFF 17FE C7D7 A057 FFFF FDDA"            /* ~..π....«◊†W.... */
	$"ADAA AFF6 A53F FFFF FDFA EFF6 F77B DF26"            /* ≠™Ø.•?.......{.& */
	$"0ABF F7AE 36ED FE5A D74A 7B4B FBFF 16EB"            /* .ø.Æ6..Z◊J{K.... */
	$"CB70 A7FF FFEB A495 5B55 6D10 A7FF FFF7"            /* Àpß...§ï[Um.ß... */
	$"AFFF DFFF EFBB 260A D5BF FFB6 6D5F DFBA"            /* Ø....ª&.’ø.∂m_.∫ */
	$"FD3F E8FB FF03 F1F5 FC1F FEFF 0FF6 96D5"            /* .?............ñ’ */
	$"B5B7 D517 FFFE FFFF AAFA BF77 FD27 0BFF"            /* µ∑’.....™.øw.'.. */
	$"FFFB EDB4 AFFD EFAD 7FAB BFFC FF03 FCFB"            /* ...¥Ø..≠.´ø..... */
	$"FE2B FEFF 0FF0 255A AD4A 92DF EFFF BF7B"            /* .+....%Z≠Jí...ø{ */
	$"FFAF F7FF DB27 0BDA BFFE BFDF 757E F5EA"            /* .Ø...'..ø.ø.u~.. */
	$"DFF8 8FFC FF03 DE3D 7F80 FEFF 0FFA 95AA"            /* ..è....=.Ä....ï™ */
	$"D564 EA4F E3FF FFBF F5FF 7AD7 FF26 0BB7"            /* ’d.O...ø..z◊.&.∑ */
	$"FFFB FFF5 DDD7 FF75 7FFB 7FFB FF02 DEBF"            /* .....◊.u.......ø */
	$"F7FE FF0F ECA2 B6AD A915 7537 FFFF F7FF"            /* .....¢∂≠©.u7.... */
	$"BDFF BFFD 240B FDFF FFDF FEEF FD5F EF7C"            /* Ω.ø.$........_.| */
	$"7FCF FAFF 00D7 FDFF 07F5 28AA D554 5509"            /* .œ...◊....(™’TU∆ */
	$"57FE FF04 F5EF EBFF EF1F 0BF7 7FF5 77F7"            /* W.............w. */
	$"FFF5 B7FB B0FA 7FF5 FF07 FC85 555A D289"            /* ..∑.∞......ÖUZ“â */
	$"A5D7 FDFF 037F BFAF FD1C FDFF 06FA FFFE"            /* •◊....øØ........ */
	$"B57D 5C7A F4FF 07D5 602B 56AA 2494 97FD"            /* µ}\z...’`+V™$îó. */
	$"FF03 DFDD F7DF 200B FDBF DDFF DFFF EBDF"            /* ...... ..ø...... */
	$"DFF2 FFDF F6FF 08FE AA92 5555 A952 415F"            /* ........™íUU©RA_ */
	$"FDFF 037F FFFE FB25 0CFF FFFD FFEA FFFA"            /* .......%........ */
	$"EAD5 7E9F DC77 FAFF 00BF FEFF 07E5 5215"            /* .’~ü.w...ø....R. */
	$"68AC 8924 5FFE FF00 F7FE FF00 7F20 0CFF"            /* h¨â$_........ .. */
	$"DFF7 FFBF F7ED 7FBF 7FFF A5BF F6FF 079A"            /* ...ø...ø..•ø...ö */
	$"84AD AA42 5489 3FFD FF03 7FFF FBED 200B"            /* Ñ≠™BTâ?....... . */
	$"FFFF BFFF DAFF FEB7 EBAF FFF4 F5FF 07FD"            /* ..ø....∑.Ø...... */
	$"A456 ED01 4AA9 5FFE FF04 FBFF FFFE FF1C"            /* §V..J©_......... */
	$"0BFF 7F6B FFF7 FFEB DFFE DFFF FBF5 FF07"            /* ...k............ */
	$"FE48 ABF6 8010 002F FAFF 00EB 19FD FF08"            /* .H´.Ä../........ */
	$"FBFF FD77 BF6F FFFF EFF6 FF07 FE64 BD7E"            /* ...wøo.......dΩ~ */
	$"8005 2523 F9FF 1A09 FFFF B7FF AFFF EBBF"            /* Ä.%#...∆..∑.Ø..ø */
	$"EADF F3FF 07F9 4157 FD40 0290 08FA FF00"            /* ......AW.@.ê.... */
	$"D722 FDFF 08F7 FFFD 6FFE 6BFF FD5F FEFF"            /* ◊"......o.k.._.. */
	$"00EF FAFF 08F9 285A FF40 0055 425F FDFF"            /* ......(Z.@.UB_.. */
	$"027F FFFB 2310 FFFF DFFF 5FFF AFBF 57BE"            /* ....#....._.ØøWæ */
	$"FFFB FFFF DFFF 5FFA FF08 F4E2 AFFD A000"            /* ......_.....Ø.†. */
	$"A485 AFFC FF01 FBBF 1EFD FF0C EFFF EADB"            /* §ÖØ....ø........ */
	$"F556 FFEF FDFF ED6F EBFA FF08 D268 75EE"            /* .V.....o....“hu. */
	$"A802 9A50 EBFA FF21 FDFF 0DBF FEFF BF5E"            /* ®.öP...!..¬ø..ø^ */
	$"BFFF EEFF FFBE D6BF 7FFB FF07 E8F1 5AB5"            /* ø....æ÷ø......Zµ */
	$"1400 A297 FBFF 01F5 BF23 11FD FAFF FFDF"            /* ..¢ó....ø#...... */
	$"FFB5 D7EB AAFF FFEF FF97 5B57 7FFB FF07"            /* .µ◊.™....ó[W.... */
	$"E2BC 6EDD 4682 2A93 FBFF 01FD FF21 11FF"            /* .ºn.FÇ*ì.....!.. */
	$"DFFF FEFF FB6E FEBA 7FBF FF55 FF54 AAAA"            /* .....n.∫.ø.U.T™™ */
	$"DFFC FF08 F5D1 D6B5 AFD3 5549 6DF9 FF24"            /* .....—÷µØ”UIm..$ */
	$"11FD F6FF FEFF FFFB AFEF DFFF FFEF 7FA6"            /* ........Ø......¶ */
	$"6DBB 6BFC FF08 FED5 752C A7E8 512D 35FB"            /* mªk....’u,ß.Q-5. */
	$"FF01 BFDF 2611 FF7F FFFB FFFA AEFE BABF"            /* ..ø.&.......Æ.∫ø */
	$"7FFF FBD4 5115 56BD FCFF 08DB C9BB C217"            /* ...‘Q.VΩ....…ª¬. */
	$"F494 A85F FDFF 03FB FFFE FF24 12D7 FFFF"            /* .î®_.......$.◊.. */
	$"FEFF FFF6 D7DF EBDF FFF4 57A9 555A D55F"            /* ....◊.....W©UZ’_ */
	$"FDFF 08FB EDBD 5A4B 3250 1605 FAFF 00D7"            /* .....ΩZK2P.....◊ */
	$"2612 FEBF FFFB FFDB DFFD B5BF 7FFF FEBA"            /* &..ø......µø...∫ */
	$"144B 6B5B 6FFD FF08 BFD5 FFF1 7B68 8021"            /* .Kk[o...ø’..{hÄ! */
	$"5BFC FF02 DFFF 7D26 00F7 FDFF 1AFD EEAF"            /* [.....}&.......Ø */
	$"FFEF FFFF FD0B C524 AAAD 27FF FFFD FFEF"            /* ......≈$™≠'..... */
	$"ED5F DD19 3408 2EAB FCFF 02EB FFEF 2412"            /* ._..4..´......$. */
	$"BEBF FFFB FFDF BBF7 6F7B BFFF FAD6 A212"            /* æø....ª.o{ø..÷¢. */
	$"B5AA 97FD FF08 5AFF DFBF 6D20 0405 47FA"            /* µ™ó...Z..øm ..G. */
	$"FF00 DF26 00BF FDFF 1AF5 DD77 FBDD FBFF"            /* ...&.ø.....w.... */
	$"FC93 6956 966A D1FF FFFB FFFE ABEB D7A4"            /* .ìiVñj—.....´.◊§ */
	$"B805 15F7 FCFF 00EF FFFF 21FB FF0C 7FDE"            /* ∏.........!..... */
	$"FFB7 FFFF FA4D 9209 69AA 0AFE FF09 FEAB"            /* .∑...Mí∆i™...∆.´ */
	$"FFFB EE6A 6552 42AF FAFF 00DF 2601 FFBF"            /* ...jeRBØ....&..ø */
	$"FEFF 1AFB FAFF ADFE FFFF FD22 D2A5 2EAD"            /* ......≠...."“•.≠ */
	$"AAFF FFF7 FFFE AB5D F7B2 7101 14AF FBFF"            /* ™.....´].≤q..Ø.. */
	$"01F7 F723 1FFF EFFF FFF7 AEBF ABFF 6BFF"            /* ...#......Æø´.k. */
	$"FFFA 95A8 95B3 6A45 7FFF FFFD 57FF F7FE"            /* ..ï®ï≥jE....W... */
	$"C914 D4A3 37F9 FF24 007F FCFF 03FD FDDB"            /* ….‘£7..$........ */
	$"FEFE FF12 4964 88DD A922 BFF7 EFFF F55E"            /* ....Idà.©"ø....^ */
	$"BFDF 694B E4B1 9FFB FF01 FAFF 271F F77F"            /* ø.iK.±ü.....'... */
	$"FFFF FAFE BFFF FEAB FFFF FEA4 9256 EB6A"            /* ....ø..´...§íV.j */
	$"897F FBDF FABF EBEB FE94 B4DA CA6F FCFF"            /* â....ø...î¥. o.. */
	$"00DF FFFF 20FC FF1A EFBD 6AFF FEBF FFFE"            /* .... ....Ωj..ø.. */
	$"AA5A 02BB B4A1 1FFB FFFD D57D 7DFF D617"            /* ™Z.ª¥°....’}}.÷. */
	$"6D61 7FF9 FF21 FDFF 1BDE FEEF FFF6 ABFF"            /* ma...!........´. */
	$"FFEA AAD5 55FD 5524 BFF7 BFF6 AFD7 D7FE"            /* ..™’U.U$ø.ø.Ø◊◊. */
	$"A95F 5540 7FF9 FF20 FDFF 1AEF FF7A ABFF"            /* ©_U@... .....z´. */
	$"FEDF FFFF AA54 057F D4A4 0FFB FFFB F57E"            /* ....™T..‘§.....~ */
	$"FD5F 6D55 F6A2 F8FF 2209 FFFE FFFF 7EFF"            /* ._mU.¢.."∆....~. */
	$"DFFF F6DF FEFF 11D5 552B F56A 295F FF7F"            /* .......’U+.j)_.. */
	$"F6AF EBAF F5A9 96AB 6FF8 FF23 00FD FEFF"            /* .Ø.Ø.©ñ´o..#.... */
	$"05EF D5DE B7BF EFFE FF12 FA55 4ABF A944"            /* ..’.∑ø.....UJø©D */
	$"4BFB FFFB F57D FABE ACD5 BBAF DFF9 FF24"            /* K....}.æ¨’ªØ...$ */
	$"09FF FAFF FDFE FFFB FFFD 7FFE FF11 FAAA"            /* ∆..............™ */
	$"27EA B4A9 2DFF FFEE BFEF AFF7 6AE3 5AEF"            /* '.¥©-...ø.Ø.j.Z. */
	$"F9FF 00EF 2209 FFFF DFFF FFEF FD5F EFDF"            /* ...."∆......._.. */
	$"FEFF 11F2 AB91 7EAA 24A7 FFFF EBAA FBF5"            /* ....´ë~™$ß...™.. */
	$"7BB6 F96E B7F8 FF21 FEFF 06FD FFFB B7FF"            /* {∂.n∑..!......∑. */
	$"FF76 FEFF 11E9 2C26 EB52 D295 FFFF FAFF"            /* .v....,&.R“ï.... */
	$"DEBF DF59 FDB5 AFF8 FF22 01FF AFFE FF19"            /* .ø.Y.µØ.."..Ø... */
	$"7FFB AFDF BEBF FFFF FAA7 957D AA55 D6FF"            /* ..Ø.æø...ßï}™U÷. */
	$"FFDB 55EF EAEB FFFE CDEF F8FF 211D EFFF"            /* ..U.....Õ...!... */
	$"FEFF FFED 5EFB FBFF FFBF FFE1 1823 AAA5"            /* ....^....ø...#™• */
	$"56B5 FFFF F6FF FB7F FF7F FE56 F7FF 221E"            /* Vµ.........V..". */
	$"F5FF FFFE B7FF EF5F 5FF6 FFDF FFD5 4F1A"            /* ....∑..__....’O. */
	$"EAB5 55AD 7FFF B76A FB55 57BF FFD5 5FF8"            /* .µU≠..∑j.UWø.’_. */
	$"FF21 1DFF F7FF FFEE EDFB FFFA BFFE FFFF"            /* .!..........ø... */
	$"A629 455A AA57 76FF FFED DFDF FFFD EFFF"            /* ¶)EZ™Wv......... */
	$"EFF7 FF1D FDFF 1777 FF5D 6D7F D77F BBFF"            /* .......w.]m.◊.ª. */
	$"D30D 134A AB5D FEBF FFB6 FBFE D55F 77F5"            /* ”¬.J´].ø.∂..’_w. */
	$"FF1B FCFF 15B7 F7FF DBFF FEFE FFDC B588"            /* .....∑........µà */
	$"2524 57F5 BFFF 6DBF F7BF FBF4 FF1F 1BFF"            /* %$W.ø.mø.ø...... */
	$"DFFF F7AD FFBB F5FD 577F BFFF AB24 A554"            /* ...≠.ª..W.ø.´$•T */
	$"B55B 7EFF FF75 D7FD D55E B7F5 FF1E FEFF"            /* µ[~..u◊.’^∑..... */
	$"18FE FFAF EF6F AFFF DF7F FF56 AA88 4A89"            /* ...Ø.oØ....V™àJâ */
	$"2BD5 7FFF DF7E BF7F FBEF F5FF 1E01 FEBF"            /* +’...~ø........ø */
	$"FDFF 15F7 FDF6 BAF7 D7FF 57B2 C924 A4AD"            /* ......∫.◊.W≤…$§≠ */
	$"7BBF FFEB BFEB DADF 7BF5 FF1E FEFF 18F7"            /* {ø..ø...{....... */
	$"FFBF FDD7 7FF7 FFFF 7DAF 4922 52AA 55DD"            /* .ø.◊....}ØI"R™U. */
	$"FFFE 9FFF BEF7 F5EF F5FF 1BFB FF15 FEFF"            /* ..ü.æ........... */
	$"EABD EAB7 FF5F 54A9 0921 16ED 7FFF F5FF"            /* .Ω.∑._T©∆!...... */
	$"D7BE BEFB F5FF 1E02 FFFF F7FE FF14 D7BA"            /* ◊ææ...........◊∫ */
	$"FFF7 7FFD 5AFF 4948 94D4 AABB FFFE AFFF"            /* ....Z.IHî‘™ª..Ø. */
	$"FDDB F7F4 FF1B FBFF 15FD FFAD 7BD5 5FFF"            /* ...........≠{’_. */
	$"FFA9 2442 0121 AF5D FFFB FFEF 7EBB 6FF5"            /* .©$B.!Ø]....~ªo. */
	$"FF1E FEFF 18DF FFFF F7AF FFDF FFFF BDFF"            /* .........Ø....Ω. */
	$"4692 9544 92D7 4BFE AFFF 7AD7 EFDF F5FF"            /* FíïDí◊K.Ø.z◊.... */
	$"1AFB FF0E FDFF BFF5 55F7 DFFF FB48 1244"            /* ......ø.U....H.D */
	$"A85B E2FE FF02 DEF5 7DF4 FF19 FAFF 13DD"            /* ®[......}....... */
	$"F7FF FF5F F57F FEA2 A511 115F 93FF BFFF"            /* ..._...¢•.._ì.ø. */
	$"F75F EFF4 FF1B FBFF 15FE FF7F FBEB EDBF"            /* ._.............ø */
	$"FFCF 8811 0448 4BD1 7FFF FEAF F6F5 7FF5"            /* .œà..HK—...Ø.... */
	$"FF17 FAFF 01DB DEFC FF06 FE80 2A22 50AD"            /* ...........Ä*"P≠ */
	$"B8FE FF02 F55F BFF4 FF1A FAFF 14FE FF5E"            /* ∏...._ø........^ */
	$"F76D 75FB DF44 0901 184D EC7F FFF6 BFF5"            /* .mu..D∆..M....ø. */
	$"EF7F F5FF 19FA FF02 EFF7 F7FE FF07 BFFF"            /* ..............ø. */
	$"A044 8051 56D4 FEFF 02D5 BFBB F4FF 19FA"            /* †DÄQV‘...’øª.... */
	$"FF13 FEF7 7F6F F75D EFFF A822 A858 955A"            /* .....o.]..®"®XïZ */
	$"7FFF FEFE F5FB F4FF 19FA FF02 EFDD FBFE"            /* ................ */
	$"FF0D 7DDF 8809 40B0 4AD4 FFFF F7DB DFBF"            /* .¬}.à∆@∞J‘.....ø */
	$"F4FF 19FA FF13 FDFE FFAF FEF7 AFEF E005"            /* .........Ø..Ø... */
	$"11AC A576 FFFF FADE F5ED F4FF 17FA FF11"            /* .¨•v............ */
	$"B7BF EFFF 7FDD FABF E809 4952 2ED9 FFFF"            /* ∑ø.....ø.∆IR.... */
	$"EFF7 F2FF 19FA FF13 FDF5 FDBF EBEF DFF7"            /* ...........ø.... */
	$"F805 25AA 0B5F FFFF FDBA BBEF F4FF 18FB"            /* ..%™._...∫ª..... */
	$"FF0D DAAF BFEF FDFE BFBA BFF0 0852 64AD"            /* .¬.Øø...ø∫ø..Rd≠ */
	$"FEFF 01D7 EFF2 FF18 FAFF 12F5 EB6D FFFF"            /* ...◊.........m.. */
	$"F5FF ABF8 0519 362E BFFF FFFD 7B6D F3FF"            /* ..´...6.ø...{m.. */
	$"18FB FF12 FEFF 7FFF BAF5 7FDB FFF0 0242"            /* ........∫......B */
	$"6495 BFFF FFD7 DFF2 FF1A FDFF 04BF FFFF"            /* dïø..◊.......ø.. */
	$"B7AF FEFF 0CBD FEAB F811 2234 B6BF FFFF"            /* ∑Ø...Ω.´.."4∂ø.. */
	$"FDF5 F2FF 1CFE FF16 7FFF FFDD FFFD FFBB"            /* ...............ª */
	$"77F7 FBFF E004 8145 2BFF FFFB 577F BFF3"            /* w.....ÅE+...W.ø. */
	$"FF1A FDFF 105F FFED DFDF 7EFF FFBF 5EDB"            /* ....._....~..ø^. */
	$"F000 8024 ACBF FEFF 00AF F2FF 18FB FF12"            /* ..Ä$¨ø...Ø...... */
	$"BF7F FEFF F55D FFF7 BFD0 0128 2A73 7FFF"            /* ø....]..ø–.(*s.. */
	$"FB5B FBF2 FF1A FDFF 04BF EFF7 7FBF FEFF"            /* .[.......ø...ø.. */
	$"07FD 7BF6 F400 0407 3DFE FF01 DD7F F2FF"            /* ..{.....=....... */
	$"19FD FF13 EBFF 5DEF FFD5 FF5A ABEE DFE8"            /* ......]..’.Z´... */
	$"00A8 0AD6 FFFF FB7F F1FF 17FB FF00 EEFE"            /* .®.÷............ */
	$"FF0D 6BDF FDFE FB7A 8005 1775 7FFF FFD6"            /* .¬k....zÄ..u...÷ */
	$"F1FF 19FE FF13 7FF7 FFFF EFB5 B5FE FBF7"            /* ...........µµ... */
	$"6BAF D445 28AA ADFF EFFE F0FF 14F8 FF0E"            /* kØ‘E(™≠......... */
	$"FEEF FFBB FDFD FF71 26AF 6EFF FFEF EFF1"            /* ...ª...q&Øn..... */
	$"FF17 FBFF 11FB FFFE AFBF B5EE F757 FD64"            /* ........Øøµ..W.d */
	$"9ABA B7FF FFFD 7FF1 FF19 FDFF 01FA FBFE"            /* ö∫∑............. */
	$"FF0E F7FF FFF7 5FFA AFF7 55AC FBFF FFBF"            /* ......_.Ø.U¨...ø */
	$"7FF1 FF14 F9FF 0AD5 BEBF F56D FADF FDE7"            /* .......’æø.m.... */
	$"4A9B FEFF 00FB F0FF 13F8 FF00 DFFE FF05"            /* Jõ.............. */
	$"BEF7 BFF7 EAEB FEFF 00FD F0FF 18FD FF0E"            /* æ.ø............. */
	$"DFFF EFFE FAFF FF77 D77B BFFB DFEB 6FFE"            /* .......w◊{ø...o. */
	$"FF00 B7F0 FF0F FBFF 09FD FFFF 5EFF FFF7"            /* ..∑.....∆...^... */
	$"FFBD 7BE9 FF14 FCFF 0BFE FFFB FFFB FF7F"            /* .Ω{............. */
	$"FD5B EFDF EFEC FF01 FBFF 0EF9 FF08 F7FF"            /* .[.............. */
	$"DBB7 5FFE FDFB F7EA FF0D F8FF 0757 FFED"            /* .∑_......¬...W.. */
	$"FBDB AFDE BFEA FF0E F9FF 08BF F7F6 FFFE"            /* ..Ø.ø......ø.... */
	$"FFF6 DFF7 EAFF 0FF9 FF09 EFDF DFEA EFAD"            /* .........∆.....≠ */
	$"7FF7 FFF7 EBFF 0FFA FF09 BFFE EFFF FFED"            /* .........∆ø..... */
	$"FFDD FFDF EAFF 3400 FD01 3C01 0701 4638"            /* ......4...<...F8 */
	$"A000 83FF"                                          /* †.É. */
};

