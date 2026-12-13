These are synthetic, offline test maps, not player files. The tests must not
write to these paths. Each 72×72 map has two players plus Gaia and requires
no game archive to load.

* v3.deche: serializer from 7af0134, using its original IDs for the resources
  on the map (fish 53, berries 54, gold 55, stone 56). Seed 2, random map 0.
* v80.deche and v92.deche: the same test scenario written independently by
  49f445a and 32ebb9d. Seed 127, random map 1, two villagers, one town center,
  fish, berries, gold, lion, crocodile, Big Momma and Photon Man. Both files
  say DCH1/version 4. Keep both; one round-trip with the latest serializer
  cannot detect changes to either legacy layout.
