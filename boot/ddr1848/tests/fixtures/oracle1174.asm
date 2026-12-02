
/tmp/ddrwork/frag.o:	file format elf64-littleaarch64

Disassembly of section .text:
    1174: b9400045     	ldr	w5, [x2]
    1178: 121070a5     	and	w5, w5, #0xffff1fff
    117c: b9000045     	str	w5, [x2]
    1180: b9400065     	ldr	w5, [x3]
    1184: 121274a5     	and	w5, w5, #0xffffcfff
    1188: b9000065     	str	w5, [x3]
    118c: b9400425     	ldr	w5, [x1, #0x4]
    1190: 531308a6     	ubfiz	w6, w5, #13, #3
    1194: b9400045     	ldr	w5, [x2]
    1198: 2a0600a5     	orr	w5, w5, w6
    119c: b9000045     	str	w5, [x2]
    11a0: b9400425     	ldr	w5, [x1, #0x4]
    11a4: b9400066     	ldr	w6, [x3]
    11a8: 53037ca5     	lsr	w5, w5, #3
    11ac: 531404a5     	ubfiz	w5, w5, #12, #2
    11b0: 2a0500c5     	orr	w5, w6, w5
    11b4: b9000065     	str	w5, [x3]
    11b8: 52800046     	mov	w6, #0x2                // =2
    11bc: b9400821     	ldr	w1, [x1, #0x8]
    11c0: 7100083f     	cmp	w1, #0x2
    11c4: 1a869021     	csel	w1, w1, w6, ls
    11c8: b9400046     	ldr	w6, [x2]
    11cc: 51000421     	sub	w1, w1, #0x1
    11d0: 7100049f     	cmp	w4, #0x1
    11d4: 2a0130c6     	orr	w6, w6, w1, lsl #12
    11d8: b9000046     	str	w6, [x2]
    11dc: 54000049     	b.ls	0x11e4 <.text+0x11e4>
    11e0: 51000884     	sub	w4, w4, #0x2
    11e4: b9401405     	ldr	w5, [x0, #0x14]
    11e8: 11007881     	add	w1, w4, #0x1e
    11ec: 1ac120a1     	lsl	w1, w5, w1
    11f0: 2a060021     	orr	w1, w1, w6
    11f4: 11007086     	add	w6, w4, #0x1c
    11f8: 52800025     	mov	w5, #0x1                // =1
    11fc: 1ac620a5     	lsl	w5, w5, w6
    1200: 2a050021     	orr	w1, w1, w5
    1204: b9000041     	str	w1, [x2]
    1208: 35000f44     	cbnz	w4, 0x13f0 <.text+0x13f0>
    120c: 12147821     	and	w1, w1, #0xfffff7ff
    1210: b9000041     	str	w1, [x2]
    1214: b9400061     	ldr	w1, [x3]
    1218: 12117821     	and	w1, w1, #0xffffbfff
    121c: b9000061     	str	w1, [x3]
    1220: b9400001     	ldr	w1, [x0]
    1224: b9400045     	ldr	w5, [x2]
    1228: 7100083f     	cmp	w1, #0x2
    122c: 1a9f17e1     	cset	w1, eq
    1230: 2a012ca1     	orr	w1, w5, w1, lsl #11
    1234: b9000041     	str	w1, [x2]
    1238: b9400001     	ldr	w1, [x0]
    123c: b9400065     	ldr	w5, [x3]
    1240: 7100103f     	cmp	w1, #0x4
    1244: 1a9f17e1     	cset	w1, eq
    1248: 2a0138a1     	orr	w1, w5, w1, lsl #14
    124c: b9000061     	str	w1, [x3]
    1250: b9400407     	ldr	w7, [x0, #0x4]
    1254: 531c6c81     	lsl	w1, w4, #4
    1258: 11002426     	add	w6, w1, #0x9
    125c: 1100182c     	add	w12, w1, #0x6
    1260: 510024e7     	sub	w7, w7, #0x9
    1264: 531f7889     	lsl	w9, w4, #1
    1268: 1100152b     	add	w11, w9, #0x5
    126c: 1ac620e7     	lsl	w7, w7, w6
    1270: b9400046     	ldr	w6, [x2]
    1274: 2a0600e7     	orr	w7, w7, w6
    1278: b9000047     	str	w7, [x2]
    127c: b9400805     	ldr	w5, [x0, #0x8]
    1280: 71000cbf     	cmp	w5, #0x3
    1284: 11002025     	add	w5, w1, #0x8
    1288: 1a9f07e6     	cset	w6, ne
    128c: 1ac520c6     	lsl	w6, w6, w5
    1290: 2a0700c7     	orr	w7, w6, w7
    1294: b9000047     	str	w7, [x2]
    1298: 52800045     	mov	w5, #0x2                // =2
    129c: 0b050028     	add	w8, w1, w5
    12a0: b9400c06     	ldr	w6, [x0, #0xc]
    12a4: 1ac628a6     	asr	w6, w5, w6
    12a8: 1ac820c6     	lsl	w6, w6, w8
    12ac: 2a0700c6     	orr	w6, w6, w7
    12b0: b9000046     	str	w6, [x2]
    12b4: 52800068     	mov	w8, #0x3                // =3
    12b8: b9401007     	ldr	w7, [x0, #0x10]
    12bc: 1ac728a5     	asr	w5, w5, w7
    12c0: 1ac120a5     	lsl	w5, w5, w1
    12c4: 2a0600a5     	orr	w5, w5, w6
    12c8: 1acc2107     	lsl	w7, w8, w12
    12cc: 0a2700a5     	bic	w5, w5, w7
    12d0: b9000045     	str	w5, [x2]
    12d4: 52800027     	mov	w7, #0x1                // =1
    12d8: 1acb20ea     	lsl	w10, w7, w11
    12dc: b9400065     	ldr	w5, [x3]
    12e0: 0a2a00aa     	bic	w10, w5, w10
    12e4: b900006a     	str	w10, [x3]
    12e8: b9401806     	ldr	w6, [x0, #0x18]
    12ec: b940004a     	ldr	w10, [x2]
    12f0: 510034c6     	sub	w6, w6, #0xd
    12f4: 0a0800c6     	and	w6, w6, w8
    12f8: 1acc20c6     	lsl	w6, w6, w12
    12fc: 2a060146     	orr	w6, w10, w6
    1300: b9000046     	str	w6, [x2]
    1304: b9401805     	ldr	w5, [x0, #0x18]
    1308: b9400066     	ldr	w6, [x3]
    130c: 510034a5     	sub	w5, w5, #0xd
    1310: d34208a5     	ubfx	x5, x5, #2, #1
    1314: 1acb20a5     	lsl	w5, w5, w11
    1318: 2a0500c5     	orr	w5, w6, w5
    131c: b9000065     	str	w5, [x3]
    1320: b9401c05     	ldr	w5, [x0, #0x1c]
    1324: 34000325     	cbz	w5, 0x1388 <.text+0x1388>
    1328: b9400045     	ldr	w5, [x2]
    132c: 11001021     	add	w1, w1, #0x4
    1330: 11001126     	add	w6, w9, #0x4
    1334: 1ac12108     	lsl	w8, w8, w1
    1338: 0a2800a8     	bic	w8, w5, w8
    133c: b9000048     	str	w8, [x2]
    1340: 1ac620e7     	lsl	w7, w7, w6
    1344: b9400065     	ldr	w5, [x3]
    1348: 0a2700a7     	bic	w7, w5, w7
    134c: b9000067     	str	w7, [x3]
    1350: b9401c05     	ldr	w5, [x0, #0x1c]
    1354: 510034a5     	sub	w5, w5, #0xd
    1358: 120004a5     	and	w5, w5, #0x3
    135c: 1ac120a1     	lsl	w1, w5, w1
    1360: b9400045     	ldr	w5, [x2]
    1364: 2a0100a1     	orr	w1, w5, w1
    1368: b9000041     	str	w1, [x2]
    136c: b9401c01     	ldr	w1, [x0, #0x1c]
    1370: b9400062     	ldr	w2, [x3]
    1374: 51003421     	sub	w1, w1, #0xd
    1378: d3420821     	ubfx	x1, x1, #2, #1
    137c: 1ac62021     	lsl	w1, w1, w6
    1380: 2a010041     	orr	w1, w2, w1
    1384: b9000061     	str	w1, [x3]
    1388: 35000244     	cbnz	w4, 0x13d0 <.text+0x13d0>
    138c: b9400001     	ldr	w1, [x0]
    1390: 7100083f     	cmp	w1, #0x2
    1394: 540001e9     	b.ls	0x13d0 <.text+0x13d0>
    1398: b9401801     	ldr	w1, [x0, #0x18]
    139c: b9402002     	ldr	w2, [x0, #0x20]
    13a0: 6b01005f     	cmp	w2, w1
    13a4: 54000080     	b.eq	0x13b4 <.text+0x13b4>
    13a8: b9400061     	ldr	w1, [x3]
    13ac: 32110021     	orr	w1, w1, #0x8000
    13b0: b9000061     	str	w1, [x3]
    13b4: b9401801     	ldr	w1, [x0, #0x18]
    13b8: b9402402     	ldr	w2, [x0, #0x24]
    13bc: 6b01005f     	cmp	w2, w1
    13c0: 54000080     	b.eq	0x13d0 <.text+0x13d0>
    13c4: b9400061     	ldr	w1, [x3]
    13c8: 32100021     	orr	w1, w1, #0x10000
    13cc: b9000061     	str	w1, [x3]
    13d0: b9400400     	ldr	w0, [x0, #0x4]
    13d4: b9400061     	ldr	w1, [x3]
    13d8: 51002400     	sub	w0, w0, #0x9
    13dc: 32040421     	orr	w1, w1, #0x30000000
    13e0: 1ac92000     	lsl	w0, w0, w9
    13e4: 2a010000     	orr	w0, w0, w1
    13e8: b9000060     	str	w0, [x3]
    13ec: d65f03c0     	ret
    13f0: b9400005     	ldr	w5, [x0]
    13f4: 510004a5     	sub	w5, w5, #0x1
    13f8: 2a056c21     	orr	w1, w1, w5, lsl #27
    13fc: b9000041     	str	w1, [x2]
    1400: 17ffff94     	b	0x1250 <.text+0x1250>
