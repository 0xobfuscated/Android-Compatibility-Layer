package runtime;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Color;
import android.os.Bundle;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.io.IOException;
import java.util.Arrays;

public final class DocumentPickerActivity extends Activity
{
    private static final int PADDING = 16;

    private File mDirectory;
    private LinearLayout mEntries;
    private TextView mLocation;

    static boolean handles(String action)
    {
        return Intent.ACTION_OPEN_DOCUMENT.equals(action) || Intent.ACTION_CREATE_DOCUMENT.equals(action)
               || Intent.ACTION_GET_CONTENT.equals(action);
    }

    @Override
    protected void onCreate(Bundle savedInstanceState)
    {
        super.onCreate(savedInstanceState);

        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        layout.setBackgroundColor(Color.WHITE);

        mLocation = row("");
        layout.addView(mLocation);

        if (Intent.ACTION_CREATE_DOCUMENT.equals(getIntent().getAction()))
        {
            addSaveControls(layout);
        }

        mEntries = new LinearLayout(this);
        mEntries.setOrientation(LinearLayout.VERTICAL);

        ScrollView scroller = new ScrollView(this);
        scroller.addView(mEntries);
        layout.addView(scroller, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));

        setContentView(layout);

        DocumentProvider.root().mkdirs();
        show(DocumentProvider.root());
    }

    private int pixels(int dips)
    {
        return Math.round(dips * getResources().getDisplayMetrics().density);
    }

    private void addSaveControls(LinearLayout layout)
    {
        int padding = pixels(PADDING);

        EditText name = new EditText(this);
        name.setTextColor(Color.BLACK);
        name.setText(getIntent().getStringExtra(Intent.EXTRA_TITLE));
        name.setPadding(padding, padding, padding, padding);
        layout.addView(name);

        Button save = new Button(this);
        save.setText("Save");
        save.setTextColor(Color.BLACK);
        save.setOnClickListener(view ->
        {
            String chosen = name.getText().toString().trim();
            if (chosen.isEmpty() || chosen.indexOf('/') >= 0 || chosen.equals("..") || chosen.equals("."))
            {
                return;
            }

            File file = new File(mDirectory, chosen);
            try
            {
                file.createNewFile();
            }
            catch (IOException failure)
            {
                android.util.Log.w("DocumentPicker", "could not create " + file, failure);
                return;
            }
            choose(file);
        });
        layout.addView(save);
    }

    private TextView row(String label)
    {
        int padding = pixels(PADDING);

        TextView row = new TextView(this);
        row.setText(label);
        row.setTextColor(Color.BLACK);
        row.setTextSize(16);
        row.setPadding(padding, padding, padding, padding);
        return row;
    }

    private void show(File directory)
    {
        mDirectory = directory;
        mLocation.setText(directory.getPath());
        mEntries.removeAllViews();

        if (!directory.equals(DocumentProvider.root()))
        {
            addEntry("..", directory.getParentFile());
        }

        File[] files = directory.listFiles();
        if (files == null)
        {
            return;
        }

        Arrays.sort(files);
        for (File file : files)
        {
            String label = file.getName();
            if (file.isDirectory())
            {
                label += "/";
            }
            addEntry(label, file);
        }
    }

    private void addEntry(String label, File file)
    {
        TextView entry = row(label);
        entry.setOnClickListener(view ->
        {
            if (file.isDirectory())
            {
                show(file);
            }
            else
            {
                choose(file);
            }
        });
        mEntries.addView(entry);
    }

    private void choose(File file)
    {
        Intent result = new Intent();
        result.setData(DocumentProvider.uriFor(file));
        result.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION
                        | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        setResult(RESULT_OK, result);
        finish();
    }
}
