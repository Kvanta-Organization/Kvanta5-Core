package=randomx

$(package)_version=2.0.1
$(package)_commit=aaafe71322df6602c21a5c72937ac284724ae561
$(package)_download_path=https://github.com/tevador/RandomX/archive
$(package)_file_name=$($(package)_commit).tar.gz
$(package)_sha256_hash=2da7e83964ac399ef6fbe06685229d6727daef3d3cccf975fd457fc6bcbb6497
$(package)_build_subdir=build
$(package)_patches=kvanta5-salt.patch

define $(package)_set_vars
  $(package)_config_opts=-DCMAKE_BUILD_TYPE=None
  $(package)_config_opts+=-DBUILD_SHARED_LIBS=OFF
  $(package)_config_opts+=-DCMAKE_POSITION_INDEPENDENT_CODE=ON
  $(package)_config_opts+=-DARCH=default
  $(package)_config_opts+=-DARCH_ID=$(host_arch)

  $(package)_cflags+=-fdebug-prefix-map=$($(package)_extract_dir)=/usr
  $(package)_cxxflags+=-fdebug-prefix-map=$($(package)_extract_dir)=/usr
  $(package)_cflags+=-fmacro-prefix-map=$($(package)_extract_dir)=/usr
  $(package)_cxxflags+=-fmacro-prefix-map=$($(package)_extract_dir)=/usr
endef

define $(package)_preprocess_cmds
  patch -p1 < $($(package)_patch_dir)/kvanta5-salt.patch
endef

define $(package)_config_cmds
  $($(package)_cmake) -S .. -B .
endef

define $(package)_build_cmds
  $(MAKE) randomx
endef

define $(package)_stage_cmds
  DESTDIR=$($(package)_staging_dir) cmake --install . && \
  mkdir -p $($(package)_staging_prefix_dir)/share/licenses/randomx && \
  cp ../LICENSE $($(package)_staging_prefix_dir)/share/licenses/randomx/LICENSE && \
  mkdir -p $($(package)_staging_prefix_dir)/share/kvanta5/randomx && \
  cp ../src/configuration.h $($(package)_staging_prefix_dir)/share/kvanta5/randomx/configuration.h
endef
