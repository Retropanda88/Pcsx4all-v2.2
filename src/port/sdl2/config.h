#define GetValue(name, var) \
        tmp = strstr(data, name); \
        if (tmp != NULL) { \
                tmp+=strlen(name); \
                while ((*tmp == ' ') || (*tmp == '=')) tmp++; \
                if (*tmp != '\n') sscanf(tmp, "%s", var); \
        }


#define GetValuel(name, var) \
        tmp = strstr(data, name); \
        if (tmp != NULL) { \
                tmp+=strlen(name); \
                while ((*tmp == ' ') || (*tmp == '=')) tmp++; \
                if (*tmp != '\n') sscanf(tmp, "%x", &var); \
        }
        
#define GetValueld(name, var) \
        tmp = strstr(data, name); \
        if (tmp != NULL) { \
                tmp+=strlen(name); \
                while ((*tmp == ' ') || (*tmp == '=')) tmp++; \
                if (*tmp != '\n') sscanf(tmp, "%ld", &var); \
        }


#define SetValue(name, var) \
        fprintf (f,"%s = %s\n", name, var);


#define SetValuel(name, var) \
        fprintf (f,"%s = %x\n", name, var);
        
#define SetValueld(name, var) \
        fprintf (f,"%s = %ld\n", name, var);
		