#ifndef ACHAI_NETWORK_CONNECTIVITY_H
#define ACHAI_NETWORK_CONNECTIVITY_H

/**
 * @brief Check internet connectivity by attempting to connect to a reliable host.
 * 
 * @return int 0 if connected, -1 if check failed (no network).
 */
int check_internet_connection(void);

#endif // ACHAI_NETWORK_CONNECTIVITY_H
