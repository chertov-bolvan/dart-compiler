package dart_objects;

public class DartInt extends DartNum {

    private final long value;

    public DartInt(long value) {
        this.value = value;
    }


    @Override
    public DartInt toInt() {
        return this;
    }

    @Override
    public DartString dartToString() {
        return new DartString(Long.toString(value));
    }

    // геттеры

    public DartBool isEven() {
        return new DartBool(value % 2 == 0 );
    }

    public DartBool isOdd() {
        return new DartBool(value % 2 != 0 );
    }



    @Override
    double doubleValue() {
        return value;
    }

    long longValue() {
        return value;
    }
}
