#ifndef NETRELAY_LOG_H
#define NETRELAY_LOG_H

#define LOG_LEVEL_DEBUG 0
#define LOG_LEVEL_INFO  1
#define LOG_LEVEL_WARN  2
#define LOG_LEVEL_ERROR 3

#ifndef CURRENT_LOG_LEVEL
#define CURRENT_LOG_LEVEL LOG_LEVEL_INFO
#endif

void log_msg(int level, const char *fmt, ...);

#define LOG_DEBUG(...) do { if (CURRENT_LOG_LEVEL <= LOG_LEVEL_DEBUG) log_msg(LOG_LEVEL_DEBUG, __VA_ARGS__); } while (0)
#define LOG_INFO(...)  do { if (CURRENT_LOG_LEVEL <= LOG_LEVEL_INFO)  log_msg(LOG_LEVEL_INFO,  __VA_ARGS__); } while (0)
#define LOG_WARN(...)  do { if (CURRENT_LOG_LEVEL <= LOG_LEVEL_WARN)  log_msg(LOG_LEVEL_WARN,  __VA_ARGS__); } while (0)
#define LOG_ERROR(...) do { if (CURRENT_LOG_LEVEL <= LOG_LEVEL_ERROR) log_msg(LOG_LEVEL_ERROR, __VA_ARGS__); } while (0)

#endif /* NETRELAY_LOG_H */
