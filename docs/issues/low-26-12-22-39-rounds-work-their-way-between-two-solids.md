# Rounds work their way between two close solids

Area: physics
Where: `src/unbound/physics/projectile.cpp`

- **A flag** on `ubd_skatepark` works its way between a pipe and a box and spends 28 ticks up to 155 mm deep: the last push moves it out of one into the other, and the test for a gap that is too small runs only after the ground or a ceiling moved the round. Running it after every push makes balls hang in a groove of 75 degrees.
- **A ball** between two solids that are closer than its diameter is thrown from one to the other on every tick (`arx_novena_ta`, solids 553 and 555, near (213200, -13700, 62400)).
Done when a round in a gap smaller than itself comes to rest outside both solids.
