/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 */
#ifndef PGY_DRIVER_OPTION_OWNER_H
#define PGY_DRIVER_OPTION_OWNER_H

#include "driver_app.h"

DriverFlags driver_parse_args(int argc, char *argv[]);
bool driver_map_birth_selector(const char *arg);
int driver_run_map_birth_oracle(int argc, char *argv[]);

#endif /* PGY_DRIVER_OPTION_OWNER_H */
