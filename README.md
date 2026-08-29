**Documento de diseño De set de Libros Interactivos**

**Estudiantes:** William Daniel Amaya Orellana y Henrry Cedeño

**Introducción:** El presente proyecto consiste en diseñar y desarrollar un sistema educativo e interactivo para niños de edades entre 5 y 10 años, este set de libros denominados “Libros mágicos” está compuesto por tres módulos físicos, cada uno dedicado a diferentes materias, las cuales son: matemáticas, ciencias e historia. Cada módulo trabaja independientemente e interactúan entre ellos mediante un sistema embebido versátil y económico.

El objetivo principal del proyecto es adaptar el proceso de aprendizaje tradicional a las tendencias actuales, lográndolo por medio de una experiencia multisensorial inmersiva. Pues al interactuar con las imágenes en las páginas el libro reproducirá cuentos respecto a la materia, además cada libro está habilitado para señalar el libro indicado para consultar cierta información que al usuario le resulte curiosa. Además de enviar por correo la información de tiempo de lectura al tutor legal.
Alcance del Proyecto: Para plasmar la idea de un libro inteligente que reaccione a la interacción del usuario se pensó en lo siguiente:

•	Cada libro contará con un Hardware embebido independiente, esto con el objetivo de que cada uno sea autónomo.

•	Las respuestas del libro se harán utilizando un ESP32 para cada uno, pues este cuenta con pines touch los cuales serán útiles.

•	El sistema de audio se implementará utilizando un DFPlayer Mini para cada libro, además de una bocina de 8ohm y 3W para cada módulo.

•	Cada ESP32, por medio de mDNS se nombrará dentro de la red de acuerdo con su materia, además de mandarse señales con UDP.

•	La alimentación será utilizando una batería Lipo de 4.7 V para cada libro además de un módulo TP4056, pues estas baterías, a diferencia de las demás, administran suficiente corriente para que el sistema trabaje, pues el ESP32 al encender el módulo WiFi exige más de 700mA.

**Limitaciones del Proyecto:** El diseño del proyecto no contempla los siguientes escenarios:

•	No es 100% interactivo, sus respuestas son más reactivas.

•	El diseño no guarda la información como las pistas de audio en la nube, sino que las almacena de manera local.

**Diagrama de contexto**
 ![Diagrama de Contexto](DiagramaDeContexto.png)
Imagen 1: Diagrama de contexto

**Diagrama de bloques**

Cada módulo comparte el mismo diagrama de bloques, esto debido a que para optimizar conexiones y programación cada uno responde y se programa de la misma manera
 ![Diagrama de Bloques](DiagramaDeBloques.png)
Imagen 2: Diagrama de bloques

**Diagrama de Software**
![Diagrama de Software](DiagramaDeSoftware.png)

Imagen 3: Diagrama de estados

**Diseño de interfaces**
 ![Interfaz HMI](InterfazHMI.png)
Imagen 4: Diagrama de Interfaz HMI
 ![Interfaz M2M](InterfazM2M.png)
Imagen 5: Diagrama de Interfaz M2M

**Alternativas de diseño**

Para este proyecto se tenía previsto desde el inicio la implementación del ESP32 como el “cerebro” de cada libro, esto teniendo en cuenta que de por sí tiene pines touch de forma nativa y que la comunicación por WiFi iba a ser más fácil. 
Asimismo, se pensó en un set de tres libros y un módulo aparte encargado de almacenar y enviar la información de lectura al tutor; sin embargo, se descartó porque desde el inicio se decidió implementar las baterías LiPo al sistema y añadir el módulo de información solo resolvería el problema de la corriente y de la vida útil de las baterías, lo cual las baterías LiPo y el módulo TP40565 ya lo hacen por si solos. Para contabilizar la actividad se usa un Reed SWITCH y un imán de neodimio en cada libro, el SWITCH en la tapa trasera y el imán en la delantera, esto para contabilizar cuánto tiempo se mantiene abierto cada libro.
Desde el inicio de planteó el uso de cartón prensado para el modelo de la maqueta, pues así se evita que se aplasten señales por error.

**Plan de test y validación:** Hay diferentes escenarios que se planea validar para designar el proyecto como exitoso o no y son los siguientes:

•	Apagar y prender la fuente de WiFi para corroborar que se reconecte el sistema.

•	Cambiar de hojas y pistas rápido para ver la velocidad de reacción.

•	El correo que recibirá el tutor es excelente para corroborar que la toma del tiempo de lectura funcione.[GU3.1][WA3.2]

•	El usuario presionará varios botones a la vez, confirmando que esto no deriva en un error.

**Consideraciones éticas:** El presente proyecto presenta distintos dilemas éticos como:

•	El niño puede sentirse vigilado al tener su actividad de lectura monitoreada, derivando en un sentimiento de obligación; sin embargo, la solución brindada, a pesar de este dilema ético, es con el objetivo de que no haya nulo interés por la lectura.

•	El niño puede distraerse con la música en vez de prestar atención a su contenido; sin embargo, este es el gancho del proyecto para atrapar a los niños al mundo de la lectura.
