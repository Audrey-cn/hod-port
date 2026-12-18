"""Source skill ID -> shared native behaviors.

Bindings are based on the per-package TXRC names and descriptions, paired
with the item tables. Timing and kinematic approximations live in spells.hpp.
Unresolved passives retain their original identifiers and fields in tables.inc.
"""
GROUPS={
    'Dart':(1551,1558,1559,1563,1567,1570,1660,1675,1683,1705,1707,1711,1731,
            1862,1868,1869,1870,1872,1875,1881,1883,1884,2061,2062,2162),
    'Axe':(1552,1659,1712,1566),
    'Water':(1553,1565,1677),
    'Return':(1554,1557,1564,1668,1680,1877,1886),
    'Ricochet':(1555,1700,2066),
    'Orbit':(1556,1653,1662,1688,1729),
    'Glide':(1560,),
    'Ball':(1561,1671),
    'Grenade':(1562,),
    'Wave':(1568,2215),
    'Charge':(1569,),
    'Field':(1651,1878),
    'Beam':(1652,1657,1676,1867,2064),
    'Flare':(1654,1666,1690,1853,1880,2067,2161),
    'Puppet':(1655,),
    'Spore':(1656,1667,1673,1699,1866,1871,1876),
    'Spike':(1658,1873),
    'Root':(1664,),
    'Familiar':(1669,1684,1694,1708,1713,1715,1717,1723),
    'Guided':(1672,1701,1702,1852,1861,1874,1882,2068,2163),
    'Arc':(1674,1704,1722,1864,1885),
    'Reach':(1679,1695,1709,1738,1739),
    'Hop':(1682,1719),
    'Guard':(1687,2214),
    'Fan':(1685,1691,1879),
    'Siphon':(1692,),
    'Float':(1698,1718),
    'Flame':(1706,1865),
    'Swarm':(1710,1716,1720,1725,1726,1727,1730,1733,1734,1735,1736,1737,1740),
    'Runner':(1721,1724,1732,2213),
    'Spirits':(1854,),
    'Drain':(1855,),
    'Heal':(1863,),
    'Bolt':(2063,),
    'Dragon':(2211,),
    'Bird':(2212,),
}
PROGRAMS={sid:code for code,keys in GROUPS.items() for sid in keys}
if len(PROGRAMS)!=sum(map(len,GROUPS.values())):
    raise ValueError('duplicate spell binding')
