* fix warning during build (here is one example, multiple libs throw it): 
```
WARNING: Target @@//src/unbound/serve:make_info_page is using implicit __init__.py creation.
  This diabolic behavior is deprecated and will be disabled by default in a
  future release.
  See https://github.com/bazel-contrib/rules_python/issues/2945

  Ensure all __init__.py files are explicitly created and
  added to the srcs or deps of your targets.

  Disable implicit creation for your module in MODULE.bazel:

    rules_python_config = use_extension("@rules_python//python/extensions:config.bzl", "config")
    rules_python_config.explicit_init_py(default = True)

  Or for a specific target by setting:

    legacy_create_init = 0

  Or globally with the following Bazel flag:

```

* pipe park -> define as dev map
* maps/tools/README.md says ground_relative defaults to true, but the compiler's default is false.
* Stars are drawn over the blue day sky => make stars optional (enabled by default) for map skyboxes; you could also add a SUN mode, one large round point (dimension similar to earth's sun in the sky)
