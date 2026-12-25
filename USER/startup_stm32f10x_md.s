                PRESERVE8
                THUMB

                AREA    RESET, DATA, READONLY
                EXPORT  __Vectors
                IMPORT  SystemInit
                IMPORT  __main
                IMPORT  SysTick_Handler

__Vectors
                DCD     0x20005000
                DCD     Reset_Handler
                DCD     Default_Handler
                DCD     Default_Handler
                DCD     Default_Handler
                DCD     Default_Handler
                DCD     Default_Handler
                DCD     0
                DCD     0
                DCD     0
                DCD     0
                DCD     Default_Handler
                DCD     Default_Handler
                DCD     0
                DCD     SysTick_Handler

                AREA    |.text|, CODE, READONLY
                EXPORT  Reset_Handler
Reset_Handler   PROC
                BL      SystemInit
                B       __main
                ENDP

Default_Handler PROC
                B       .
                ENDP

                END
